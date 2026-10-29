# TODO

Open questions and work that has to be settled before Clipforge is distributed. Not legal advice: the licensing
items need a lawyer's look before a commercial release.

## Licensing (before any public or commercial release)

### FFmpeg (LGPL 2.1+)

- [x] Built without `--enable-gpl` / `--enable-nonfree`: the BtbN `lgpl-shared` build (ADR 0002, 0004).
- [x] Linked dynamically (`avcodec-*.dll` etc. next to the exe), so users can replace the DLLs.
- [ ] Ship the LGPL text and a notice ("This software uses libraries from the FFmpeg project under the
      LGPLv2.1") in an About/Licenses window and in the installer.
- [ ] Offer the exact FFmpeg source of the shipped build (BtbN tag `autobuild-2026-10-28-19-47`, `n9.0.2-37`):
      a download link or a copy hosted by us, kept for as long as we distribute that binary.
- [ ] Do not ship FFmpeg's `ffmpeg.exe`/`ffprobe.exe` unless needed (we only use the libraries).
- [ ] Check the third-party libraries inside the BtbN build (libaom, SVT-AV1, libvpx, OpenH264, …): each has
      its own licence and notice requirements.

### H.264 / AAC / HEVC patents (separate from software licences)

The LGPL covers FFmpeg's code, **not the patents** on the formats. Encoding and decoding H.264, HEVC and AAC
is covered by patent pools (Via LA, formerly MPEG LA, for AVC and AAC; Access Advance / Via LA for HEVC).

- [ ] Decide who pays royalties for H.264/AAC encoding in Produce. Options:
  - **Hardware/OS encoders** (NVENC, Quick Sync, AMF, Media Foundation `h264_mf`): the GPU/OS vendor holds the
    licence for its encoder; this is the usual way for desktop apps. Today NVENC is tried first.
  - **OpenH264 from Cisco's own binary** (`openh264-*.dll` downloaded from Cisco at install/first use): Cisco
    pays the AVC royalties *only* for its binary. The OpenH264 compiled into the BtbN FFmpeg build is **not**
    covered → either drop `libopenh264` from our encoder list for releases, or load Cisco's DLL.
  - Our own H.264 licence from Via LA (free up to a volume threshold, check current terms).
- [ ] AAC encoding (FFmpeg's native `aac` encoder): AAC patents — check Via LA AAC terms or use the OS encoder
      (`aac_mf` on Windows, AudioToolbox on macOS).
- [ ] Decoding H.264/HEVC/AAC: prefer the OS decoders (Media Foundation, VideoToolbox) via FFmpeg hwaccel where
      possible, or cover decoding under the same licence decision.
- [ ] Consider royalty-free alternatives as Produce presets: AV1 (`libsvtav1`, `libaom`), VP9 (`libvpx`) in
      WebM/MP4, Opus audio. Many players and sites accept them; offer them alongside MP4/H.264.
- [ ] The MPEG-4 Part 2 fallback encoder (`mpeg4`) is also patent-encumbered (pool mostly expired; verify).

### x264 / x265

- [x] Not used: they are GPL and would force the whole app under GPL (or a commercial x264 licence).
- [ ] The sample Library videos (`assets/library/*.mp4`) were encoded once with the developer's ffmpeg using
      libx264. The *output* is not GPL, but re-encode them with an LGPL encoder (or AV1/VP9) before release to
      keep the provenance clean.

### Qt (LGPL 3)

- [x] Qt modules used are available under LGPLv3 (qtbase, qtmultimedia); linked dynamically.
- [ ] Ship the LGPLv3 text, a Qt notice, and a way to get Qt's source for the shipped version (6.11.3).
- [ ] LGPLv3 requires that users can replace the Qt libraries (installation information): fine for a plain
      Windows install; check before any locked-down store (Microsoft Store, Mac App Store) distribution.
- [ ] Qt Multimedia ships its own FFmpeg (`avcodec-61` etc.) for its media backend: same notices apply, or
      force the `windows` media backend and drop Qt's FFmpeg plugin from the package.

### Our own assets

- [x] Icons and the app icon are drawn in code (no third-party icon sets).
- [x] Library samples are generated (gradients, synthesised sounds) — no third-party content. See
      `assets/library/README.md`.
- [ ] Pick the licence for Clipforge itself and for the sample assets (e.g. CC0 for the samples).

## Security audit (before publishing on GitHub)

- [ ] Audit the whole repository and publish the report with it (e.g. `docs/security-audit.md`, plus a
      `SECURITY.md` with how to report issues).
- [ ] History and files: no secrets, tokens, personal paths or private media in any commit (scan with a tool such
      as gitleaks), `.gitignore` covers `deps/`, `build/`, local settings.
- [ ] MCP automation: the local pipe is user-only (`UserAccessOption`); check what a same-user process can do
      through it (open/save/produce write files anywhere the user can), limit paths if needed, and document the
      trust model (ADR 0011).
- [ ] Untrusted input: project files (`*.cfproj` JSON), media files through FFmpeg (keep FFmpeg current, fuzz the
      probe/decode path), Library files.
- [ ] Dependencies: pinned versions and checksums of Qt and FFmpeg (`scripts/deps.sh`), known CVEs in those versions.
- [ ] Build hardening: MSVC `/guard:cf`, `/DYNAMICBASE`, `/HIGHENTROPYVA`, signed binaries for releases.
- [ ] GitHub settings: branch protection, Dependabot/secret scanning, code scanning (CodeQL for C++).

## Product

- [ ] macOS: dependencies (Qt, an LGPL FFmpeg build), `.icns` icon, signing and notarisation.
- [ ] An installer (Windows: MSIX or Inno Setup) with the licence notices above.
- [ ] Media probing still runs on the UI thread (large imports freeze the window briefly).
- [ ] Noise removal is a gate + low cut (ADR 0013): it does not clean noise under speech. A spectral method (FFmpeg
      `afftdn` through libavfilter, or our own FFT with noise training like Camtasia's) would match the reference.
