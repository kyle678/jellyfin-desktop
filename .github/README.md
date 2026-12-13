# Jellyfin Desktop: GPU select (unofficial fork)

> [!IMPORTANT]
> **This is an unofficial fork** of [jellyfin/jellyfin-desktop](https://github.com/jellyfin/jellyfin-desktop). It is not made, endorsed or supported by the Jellyfin project. Please report problems with this build here, not to the Jellyfin team.

It is the official Jellyfin desktop client with one addition: a **Rendering GPU** setting on Windows.

## Why

On a Windows desktop with two GPUs, the official client always renders on the GPU that drives the primary display. Choosing another GPU for it in Windows Settings (Graphics → "Power saving" / "High performance") makes it crash on start with a black window. Windows applies that choice only to Direct3D, and the client draws with OpenGL, so the app ends up split across two GPUs.

This matters if you want Jellyfin on an integrated GPU, for example to keep a discrete GPU free for games or local AI models, while your main monitor is plugged into the discrete one.

## The Rendering GPU setting

**Client Settings → Video → Rendering GPU**:

- **Default (primary display's GPU):** the same behaviour as the official client.
- **Your integrated GPU (power saving)** or **your discrete GPU (high performance):** shown with their names. They are only offered when the PC has one of each.

Picking a GPU switches the app to the bundled [Mesa](https://mesa3d.org) OpenGL-on-Direct3D 12 driver, which runs on the GPU you chose. It also sets the Windows per-app graphics preference for Jellyfin Desktop, and removes it again if you go back to Default. In this mode the web interface is drawn on the CPU, because Mesa cannot share it with the GPU. Video decoding and playback stay on the GPU. Restart the app after changing the setting.

## Downloads

Windows installer and portable ZIP: [Releases](https://github.com/kyle678/jellyfin-desktop/releases).

A GitHub Actions workflow ([sync-upstream](workflows/sync-upstream.yml)) checks the official repository every day. When there are new commits, it rebases this fork's changes onto them, builds, and publishes a new release only if the build succeeds. Each release says which upstream commit it is based on.

## Everything else

Building, file locations and all other documentation are in the [upstream README](../README.md).

## Third-party components

Releases bundle Mesa from [mesa-dist-win](https://github.com/pal1000/mesa-dist-win) in the `mesa` folder: `opengl32.dll`, `libgallium_wgl.dll` and Microsoft's `dxil.dll`. Mesa's license is included as `mesa/LICENSE-mesa.rst`. Jellyfin Desktop itself is licensed under the [GPL v2](../LICENSE).
