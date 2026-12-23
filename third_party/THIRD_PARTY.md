# Third-party software

The Windows package dynamically links to the LGPL build of libmpv from
zhongfly/mpv-winbuild. Keep this notice with the package. You can replace
libmpv-2.dll with another ABI-compatible build.

- [Pinned binary package and checksums](https://github.com/zhongfly/mpv-winbuild/releases/tag/2026-12-20-ec87451370)
- [Build log with dependency revisions](https://github.com/zhongfly/mpv-winbuild/actions/runs/50622360782)
- [Build scripts and LGPL configuration](https://github.com/zhongfly/mpv-winbuild/tree/4b2acbd735cb8ed6501fdcd910e152a84221163f)
- [mpv source at the packaged revision](https://github.com/mpv-player/mpv/tree/ec87451370bfe19ad36976bc27658cce1648828d)
- [mpv licensing terms](https://github.com/mpv-player/mpv/blob/ec87451370bfe19ad36976bc27658cce1648828d/Copyright)
- [FFmpeg source](https://github.com/FFmpeg/FFmpeg/tree/34cdb7c1e)
- [GNU Lesser General Public License 2.1](https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html)

The pinned LGPL ffmpeg.exe from the same build is downloaded by
`scripts/setup-libmpv.ps1` for CI test fixture generation only and is not
bundled in the release packages. Timeline thumbnails are rendered directly via
libmpv's software render API. See LICENSE.LGPL for the license text.

The Windows package includes the Vulkan loader built from
[KhronosGroup/Vulkan-Loader 1.4.370](https://github.com/KhronosGroup/Vulkan-Loader/tree/664d675319b3b59671709f9af46563ac65a51e6b)
with matching [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers/tree/ca4ece43971296ea761ab4d80425b2bdc142db71).
See VULKAN-LOADER-LICENSE.txt for the license terms.

For the SDK layout and local build scripts, see [the libmpv setup guide](mpv/README.txt). The Windows packages include these third-party binaries and the license files listed above.
