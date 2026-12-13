#ifndef RENDERINGGPU_H
#define RENDERINGGPU_H

#include <QStringList>

// Lets the user render on a GPU other than the one driving the primary display.
//
// On Windows, desktop OpenGL always runs on the primary display's GPU: the per-app
// "Power saving / High performance" choice only applies to Direct3D. Qt Quick and
// libmpv draw with OpenGL while QtWebEngine and video decoding use Direct3D, so
// picking another GPU in Windows Settings splits the app across two GPUs and it
// crashes. When the user picks a GPU here we load Mesa's OpenGL-on-D3D12 driver
// from the "mesa" folder next to the executable instead of the system OpenGL, and
// set the per-app preference so that every part of the app lands on that GPU.
namespace RenderingGpu
{
  // Call once the active profile is known and before QApplication is created and
  // libmpv (delay-loaded) is first used. Returns extra Chromium flags to pass on.
  QStringList applyEarly();

  // Call after the settings are loaded: names the GPUs in the setting's choices.
  void populateChoices();
}

#endif // RENDERINGGPU_H
