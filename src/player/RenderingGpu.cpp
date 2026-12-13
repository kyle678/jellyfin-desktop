#include "RenderingGpu.h"

#include <QtGlobal>
#include <QDebug>
#include <QVariant>

#include "settings/SettingsComponent.h"

#define RENDERING_GPU_KEY "renderingGpu"

#ifdef Q_OS_WIN

#include <qt_windows.h>
#include <initguid.h>
#include <dxcore.h>
#include <wrl/client.h>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace
{

// Where Windows Settings stores the per-app GPU choice: one REG_SZ value per
// executable path, holding "Name=value;" fields such as "GpuPreference=1;".
const wchar_t* const USER_GPU_PREFERENCES = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";

// Remembers that we wrote GpuPreference ourselves, so that going back to the
// default only removes a preference we set and never one the user set.
const wchar_t* const OWNED_PREFERENCES = L"Software\\Jellyfin Desktop\\RenderingGpu";

const QString GPU_PREFERENCE_FIELD = QStringLiteral("GpuPreference");

enum class Mode
{
  Default,          // whatever GPU drives the primary display, system OpenGL
  PowerSaving,      // GpuPreference=1, usually the integrated GPU
  HighPerformance   // GpuPreference=2, usually the discrete GPU
};

Mode modeFromSetting(const QVariant& value)
{
  const QString mode = value.toString();
  if (mode == "powersaving")
    return Mode::PowerSaving;
  if (mode == "highperformance")
    return Mode::HighPerformance;
  return Mode::Default;
}

std::wstring executablePath()
{
  std::wstring path(MAX_PATH, L'\0');
  for (;;)
  {
    DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0)
      return {};
    if (length < path.size())
    {
      path.resize(length);
      return path;
    }
    path.resize(path.size() * 2);
  }
}

bool fileExists(const std::wstring& path)
{
  DWORD attributes = GetFileAttributesW(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

QString readPreferenceString(const std::wstring& exe)
{
  DWORD size = 0;
  if (RegGetValueW(HKEY_CURRENT_USER, USER_GPU_PREFERENCES, exe.c_str(), RRF_RT_REG_SZ,
                   nullptr, nullptr, &size) != ERROR_SUCCESS || size == 0)
    return {};

  std::wstring buffer(size / sizeof(wchar_t), L'\0');
  if (RegGetValueW(HKEY_CURRENT_USER, USER_GPU_PREFERENCES, exe.c_str(), RRF_RT_REG_SZ,
                   nullptr, buffer.data(), &size) != ERROR_SUCCESS)
    return {};

  return QString::fromWCharArray(buffer.c_str());
}

void writePreferenceString(const std::wstring& exe, const QString& value)
{
  if (value.isEmpty())
  {
    RegDeleteKeyValueW(HKEY_CURRENT_USER, USER_GPU_PREFERENCES, exe.c_str());
    return;
  }

  const std::wstring data = value.toStdWString();
  RegSetKeyValueW(HKEY_CURRENT_USER, USER_GPU_PREFERENCES, exe.c_str(), REG_SZ, data.c_str(),
                  static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t)));
}

// Returns the value of GpuPreference in a preference string, or -1 if it is not set.
int gpuPreferenceIn(const QString& preferences)
{
  for (const QString& field : preferences.split(';', Qt::SkipEmptyParts))
  {
    if (field.section('=', 0, 0).trimmed() == GPU_PREFERENCE_FIELD)
      return field.section('=', 1).trimmed().toInt();
  }
  return -1;
}

// Sets (value >= 0) or removes (value < 0) GpuPreference, keeping the other fields.
QString withGpuPreference(const QString& preferences, int value)
{
  QStringList fields;
  for (const QString& field : preferences.split(';', Qt::SkipEmptyParts))
  {
    if (field.section('=', 0, 0).trimmed() != GPU_PREFERENCE_FIELD)
      fields << field;
  }
  if (value >= 0)
    fields.prepend(QString("%1=%2").arg(GPU_PREFERENCE_FIELD).arg(value));
  return fields.isEmpty() ? QString() : fields.join(';') + ';';
}

int ownedPreference(const std::wstring& exe)
{
  DWORD value = 0;
  DWORD size = sizeof(value);
  if (RegGetValueW(HKEY_CURRENT_USER, OWNED_PREFERENCES, exe.c_str(), RRF_RT_REG_DWORD,
                   nullptr, &value, &size) != ERROR_SUCCESS)
    return -1;
  return static_cast<int>(value);
}

void setGpuPreference(const std::wstring& exe, int value)
{
  const QString current = readPreferenceString(exe);
  if (gpuPreferenceIn(current) != value)
    writePreferenceString(exe, withGpuPreference(current, value));

  DWORD owned = static_cast<DWORD>(value);
  RegSetKeyValueW(HKEY_CURRENT_USER, OWNED_PREFERENCES, exe.c_str(), REG_DWORD, &owned, sizeof(owned));
}

// Undoes setGpuPreference(), unless the user has changed the preference since.
void releaseGpuPreference(const std::wstring& exe)
{
  const int owned = ownedPreference(exe);
  if (owned < 0)
    return;

  const QString current = readPreferenceString(exe);
  if (gpuPreferenceIn(current) == owned)
  {
    writePreferenceString(exe, withGpuPreference(current, -1));
    qInfo() << "Rendering GPU: removed the per-app GPU preference set for a previous choice";
  }
  RegDeleteKeyValueW(HKEY_CURRENT_USER, OWNED_PREFERENCES, exe.c_str());
}

struct Gpu
{
  QString name;
  bool integrated = false;
};

// Lists the hardware GPUs that can run Direct3D 12, as Mesa's D3D12 backend needs.
// DXGI's EnumAdapterByGpuPreference is no use here: once the per-app preference is
// set it returns the preferred GPU for every requested order, hiding the other one.
std::vector<Gpu> hardwareGpus()
{
  std::vector<Gpu> gpus;

  ComPtr<IDXCoreAdapterFactory> factory;
  if (FAILED(DXCoreCreateAdapterFactory(IID_PPV_ARGS(&factory))))
    return gpus;

  ComPtr<IDXCoreAdapterList> list;
  const GUID attributes[] = { DXCORE_ADAPTER_ATTRIBUTE_D3D12_GRAPHICS };
  if (FAILED(factory->CreateAdapterList(1, attributes, IID_PPV_ARGS(&list))))
    return gpus;

  for (uint32_t i = 0; i < list->GetAdapterCount(); i++)
  {
    ComPtr<IDXCoreAdapter> adapter;
    if (FAILED(list->GetAdapter(i, IID_PPV_ARGS(&adapter))))
      continue;

    bool hardware = false;
    if (FAILED(adapter->GetProperty(DXCoreAdapterProperty::IsHardware, &hardware)) || !hardware)
      continue;

    Gpu gpu;
    adapter->GetProperty(DXCoreAdapterProperty::IsIntegrated, &gpu.integrated);

    size_t size = 0;
    if (SUCCEEDED(adapter->GetPropertySize(DXCoreAdapterProperty::DriverDescription, &size)) && size > 0)
    {
      std::vector<char> description(size);
      if (SUCCEEDED(adapter->GetProperty(DXCoreAdapterProperty::DriverDescription, size, description.data())))
        gpu.name = QString::fromUtf8(description.data()).trimmed();
    }

    gpus.push_back(gpu);
  }

  return gpus;
}

} // namespace

/////////////////////////////////////////////////////////////////////////////////////////
QStringList RenderingGpu::applyEarly()
{
  Mode mode = modeFromSetting(SettingsComponent::readPreinitValue(SETTINGS_SECTION_VIDEO, RENDERING_GPU_KEY));

  const std::wstring exe = executablePath();
  if (exe.empty())
    return {};

  const std::wstring mesaDir = exe.substr(0, exe.find_last_of(L"\\/") + 1) + L"mesa";
  const std::wstring mesaOpenGL = mesaDir + L"\\opengl32.dll";

  if (mode != Mode::Default && !fileExists(mesaOpenGL))
  {
    qWarning() << "Rendering GPU: Mesa not found at" << QString::fromStdWString(mesaDir)
               << "- using the primary display's GPU";
    mode = Mode::Default;
  }

  if (mode == Mode::Default)
  {
    releaseGpuPreference(exe);
    return {};
  }

  // Set before anything in this process creates a DXGI factory: Mesa's D3D12 backend
  // and the video decoder pick their adapter through DXGI, which reads this preference.
  const int preference = (mode == Mode::PowerSaving) ? 1 : 2;
  setGpuPreference(exe, preference);

  // Load Mesa's opengl32.dll before libmpv, which imports opengl32.dll and is
  // delay-loaded: Windows then hands libmpv (and Qt, which loads "opengl32.dll" by
  // name) the module that is already loaded instead of the system one. The DLL
  // directory lets Mesa find libgallium_wgl.dll and dxil.dll next to it.
  SetDllDirectoryW(mesaDir.c_str());
  HMODULE mesa = LoadLibraryExW(mesaOpenGL.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (!mesa)
  {
    qWarning() << "Rendering GPU: failed to load" << QString::fromStdWString(mesaOpenGL)
               << "error" << GetLastError() << "- using the primary display's GPU";
    SetDllDirectoryW(nullptr);
    releaseGpuPreference(exe);
    return {};
  }

  if (qEnvironmentVariableIsEmpty("GALLIUM_DRIVER"))
    qputenv("GALLIUM_DRIVER", "d3d12");

  qInfo() << "Rendering GPU:" << (mode == Mode::PowerSaving ? "power saving" : "high performance")
          << "via Mesa OpenGL on D3D12";

  // QtWebEngine passes its GPU-rendered frames to Qt through WGL_NV_DX_interop,
  // which Mesa does not provide, and crashes without it. Render the web UI on the CPU.
  return { "--disable-gpu" };
}

/////////////////////////////////////////////////////////////////////////////////////////
void RenderingGpu::populateChoices()
{
  QVariantList choices;
  auto addChoice = [&choices](const QString& value, const QString& title)
  {
    QVariantMap entry;
    entry["value"] = value;
    entry["title"] = title;
    choices << entry;
  };

  addChoice("default", "Default (primary display's GPU)");

  // Windows maps "power saving" to an integrated GPU and "high performance" to a
  // discrete one, so offer the choice only when there is one of each.
  QString integrated, discrete;
  for (const Gpu& gpu : hardwareGpus())
  {
    QString& slot = gpu.integrated ? integrated : discrete;
    if (slot.isEmpty())
      slot = gpu.name.isEmpty() ? QStringLiteral("Unnamed GPU") : gpu.name;
  }

  if (!integrated.isEmpty() && !discrete.isEmpty())
  {
    addChoice("powersaving", integrated + " (power saving)");
    addChoice("highperformance", discrete + " (high performance)");
    qInfo() << "Rendering GPU: choices are" << integrated << "(power saving) and"
            << discrete << "(high performance)";
  }
  else
  {
    qInfo() << "Rendering GPU: no integrated and discrete GPU pair found, offering the default only";
  }

  // Keep a saved choice visible even if that GPU is gone, so the user can switch back.
  const QString current = SettingsComponent::Get().value(SETTINGS_SECTION_VIDEO, RENDERING_GPU_KEY).toString();
  if (current == "powersaving" && choices.size() == 1)
    addChoice("powersaving", "Power-saving GPU [not found]");
  else if (current == "highperformance" && choices.size() == 1)
    addChoice("highperformance", "High-performance GPU [not found]");

  SettingsComponent::Get().updatePossibleValues(SETTINGS_SECTION_VIDEO, RENDERING_GPU_KEY, choices);
}

#else

/////////////////////////////////////////////////////////////////////////////////////////
QStringList RenderingGpu::applyEarly()
{
  return {};
}

/////////////////////////////////////////////////////////////////////////////////////////
void RenderingGpu::populateChoices()
{
}

#endif
