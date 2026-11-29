# RB4PC branding

The canonical project artwork is stored in `assets/branding` with concise,
stable names. `logo1.png` through `logo4.png` preserve the four logo variants;
`logo4.png` is the banner shown at the top of the repository README. `icon.png`
is the current project/repository icon, while `icon1.png` and `icon2.png`
preserve the earlier iterations.

The repository README and the Builder GUI both use `logo4.png`, keeping the
project identity consistent across GitHub and the native application.

`assets/windows/rb4pc.ico` is the current Windows executable icon resource.
`assets/windows/rb4pc.rc` embeds it as `IDI_RB4PC_ICON`. CMake attaches this
resource to every shipped Windows executable so Explorer, shortcuts, and native
windows use one consistent project identity.