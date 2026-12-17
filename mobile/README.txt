S.T.A.L.K.E.R. mobile port - sources (snapshot 2026-12-09)

Three folders = three game parts, each a full engine tree (fork of OpenXRay xray-16 with the Android/iOS port):
  SoC_Shadow_of_Chernobyl   - Shadow of Chernobyl   (git branch soc-support)
  CS_Clear_Sky              - Clear Sky             (git branch cs-patch1)
  CoP_Call_of_Pripyat       - Call of Pripyat       (git branch android-cop)

Each folder includes uncommitted work present on 2026-12-09. Externals/* (submodules) are included
as plain files WITH local edits (LuaJIT, luabind have our changes).

Start here: CLAUDE.md / PROGRESS*.md in each folder; the Android project is in android/.

NOT included: game resources (.db archives), keystores and local.properties, APK/IPA builds, logs,
the xrMPE docs/backups, git history.

BUILD INSTRUCTIONS: see BUILD.md (Russian) - Android APK build, patch/full APK packing, iOS IPA (iOS code is in the separate iOS archive).
