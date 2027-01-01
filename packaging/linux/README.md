# Linux packaging notes

The Linux build produces `downpour` plus the shared runtime libraries
`librexruntime*.so` and (when Tracy is enabled in the build configuration)
`libTracyClient*.so`. The host is linked with `$ORIGIN` RPATH, so shared
libraries must sit in the same directory as the executable.

A distro-friendly layout is:

```text
/usr/lib/downpour/downpour
/usr/lib/downpour/librexruntimerd.so
/usr/lib/downpour/libTracyClientrd.so
/usr/bin/downpour -> /usr/lib/downpour/downpour
/usr/share/applications/downpour.desktop
/usr/share/icons/hicolor/256x256/apps/downpour.png
```

Build/install example (choose an install prefix such as `/usr` or
`/usr/local`; `DESTDIR` may be used for staging a package):

```bash
install -d "$DESTDIR/usr/lib/downpour"
install -m755 out/build/linux-amd64-relwithdebinfo/downpour \
    "$DESTDIR/usr/lib/downpour/downpour"
install -m755 out/build/linux-amd64-relwithdebinfo/librexruntime*.so \
    "$DESTDIR/usr/lib/downpour/"
if ls out/build/linux-amd64-relwithdebinfo/libTracyClient*.so >/dev/null 2>&1; then
    install -m755 out/build/linux-amd64-relwithdebinfo/libTracyClient*.so \
        "$DESTDIR/usr/lib/downpour/"
fi
install -d "$DESTDIR/usr/bin"
ln -sf /usr/lib/downpour/downpour "$DESTDIR/usr/bin/downpour"
install -Dm644 packaging/linux/downpour.desktop \
    "$DESTDIR/usr/share/applications/downpour.desktop"
install -Dm644 packaging/linux/downpour.png \
    "$DESTDIR/usr/share/icons/hicolor/256x256/apps/downpour.png"
```

Because `/usr/lib/downpour` and `/usr/bin` are not writable by the user, the
host and SDK automatically fall back to the XDG paths:

- config: `$XDG_CONFIG_HOME/downpour/downpour.toml` (default
  `~/.config/downpour/downpour.toml`)
- saves/user data: `$XDG_DATA_HOME/downpour` (default
  `~/.local/share/downpour`)
- cache: `$XDG_CACHE_HOME/downpour` (default `~/.cache/downpour`)
- logs: `$XDG_STATE_HOME/downpour/logs` (default
  `~/.local/state/downpour/logs`)

Game data is user-supplied. By default a read-only install looks for it in
`~/.local/share/downpour/assets`; the first-run ISO installer extracts it
there, or users can set `game_data_root` in `downpour.toml` or pass
`--game_data_root /path/to/assets`.

The window currently requires X11/XWayland (`GDK_BACKEND=x11`); list
`xorg-xwayland` / `xwayland` as a runtime dependency and include GTK 3, Vulkan
loader/driver, and an audio stack (PipeWire/PulseAudio/ALSA) in the package
dependencies. `libXi` is optional at build time (XInput2 raw mouse motion) and
`curl` or `wget` is an optional runtime dependency for the Title Update
download wizard.
