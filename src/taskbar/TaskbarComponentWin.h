#ifndef TASKBARCOMPONENTWIN_H
#define TASKBARCOMPONENTWIN_H

#include "QWinTaskbarStubs.h"

#include <wrl.h>
#include <Windows.Media.h>

#include <QElapsedTimer>

#include "TaskbarComponent.h"

class TaskbarComponentWin : public TaskbarComponent
{
public:
  TaskbarComponentWin(): TaskbarComponent(nullptr) {}
  ~TaskbarComponentWin() override;
  virtual void setWindow(QQuickWindow* window) override;

private:
  void onPauseClicked();
  void onPrevClicked();
  void onNextClicked();
  void setProgress(quint64 value);
  void setControlsVisible(bool value);
  void setPaused(bool value);
  void initializeMediaTransport(HWND hwnd);
  void onMetaData(const QVariantMap &meta, QUrl baseUrl);
  void setAudioMeta(const QVariantMap &meta);
  void setVideoMeta(const QVariantMap &meta);
  void setThumbnail(const QVariantMap &meta, QUrl baseUrl);
  void playing();
  void stopped();
  void paused();
  void onPositionUpdate(quint64 position);
  void onPlaybackRateChanged(double rate);
  void updateTimeline();
  void clearTimeline();
  void sendTimeline(qint64 position, qint64 duration);

  HRESULT buttonPressed(ABI::Windows::Media::ISystemMediaTransportControls* sender,
    ABI::Windows::Media::ISystemMediaTransportControlsButtonPressedEventArgs* args);
  HRESULT positionChangeRequested(ABI::Windows::Media::IPlaybackPositionChangeRequestedEventArgs* args);

  QWinTaskbarButton* m_button;
  QWinThumbnailToolBar* m_toolbar;
  QWinThumbnailToolButton* m_pause;
  QWinThumbnailToolButton* m_prev;
  QWinThumbnailToolButton* m_next;

  bool m_initialized;
  EventRegistrationToken m_buttonPressedToken;
  EventRegistrationToken m_positionChangeToken{};
  Microsoft::WRL::ComPtr<ABI::Windows::Media::ISystemMediaTransportControls> m_systemControls;
  Microsoft::WRL::ComPtr<ABI::Windows::Media::ISystemMediaTransportControls2> m_systemControls2;
  Microsoft::WRL::ComPtr<ABI::Windows::Media::ISystemMediaTransportControlsDisplayUpdater> m_displayUpdater;
  Microsoft::WRL::ComPtr<ABI::Windows::Storage::Streams::IRandomAccessStreamReference> m_thumbnail;

  // What the system was last told, to notice when the real position differs from it.
  QElapsedTimer m_timelineAge;
  qint64 m_timelinePosition = 0;
  double m_playbackRate = 1.0;
  bool m_isPaused = false;
  bool m_isLive = false;
};

#endif // TASKBARCOMPONENTWIN_H
