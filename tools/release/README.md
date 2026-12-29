# Releases

A release is each shipping machine's own plugin (`-DLEMUS_MACHINES`, for now `tb303;tr909;tr808;virusc;qvgt;sh101;rat;xpander;bsrack;ms20;qv;drumulator;korgm1;hr16;hr16b;tr606;minimoog;proone;sp12;qv2;proteus;matrix1000;vortex;bbe362;a3630;la2a;tr707;h3000;ry30;r100`),
each a download of its own: the TB-303 is **ro-mono-303**, the TR-909 **ro-drums-909**, the TR-808 **ro-drums-808**, the Virus C **ac-digital-vc**, the QuadraVerb GT **al-fx-quadgt**, the SH-101 **ro-mono-101**, the ProCo RAT **pr-dist-r** (an effect, no standalone app), the Oberheim Xpander **ob-poly-xp**, the Novation Bass Station Rack **no-mono-bsr**, the Korg MS-20 **ko-mono-20**, the Alesis QuadraVerb **al-fx-quad** (an effect), the E-mu Drumulator **em-drums-d**, the Korg M1 **ko-digital-1**, the Alesis HR-16 **al-drums-16**, the Alesis HR-16:B **al-drums-16b**, the Roland TR-606 **ro-drums-606**, the Moog Minimoog Model D **mo-mono-mmd**, the Sequential Circuits Pro-One **se-mono-p1**, the E-mu SP-12 Turbo **em-drums-12**, the Alesis QuadraVerb 2 **al-fx-quad2** (an effect, no standalone app), the E-mu Proteus/1 XR **em-digital-p1**, the Oberheim Matrix-1000 **ob-poly-1000**, the Lexicon Vortex **lx-fx-v** (an effect, no standalone app), the BBE 362 Sonic Maximizer **bb-exciter-362** (an effect, no standalone app), the Alesis 3630 **al-comp-3630** (an effect, no standalone app), the Teletronix LA-2A **te-comp-2a** (an effect, no standalone app), the Roland TR-707 **ro-drums-707**, the Yamaha RY30 **ya-drums-30**, the Kawai R-100 **ka-drums-100**, the Eventide H3000 **ev-fx-3000** (an effect, no standalone app). A machine's plugin is the host with that
machine alone, declared in its `machine.cmake` (`lemus_plugin`: name, plugin code, description,
whether it has a standalone app, its version). The all-in-one Lemus and Lemus FX don't ship. Each
plugin has its own version (`lemus_plugin(... VERSION x.y.z)`) and is released on its own: a
release raises the versions of the plugins in it and builds only those. Each release's source is
published at https://github.com/lemus-dev/lemus (AGPLv3), tagged `<plugin>-v<version>`
(`ro-drums-808-v0.1.0`); a release of several plugins tags the same commit once per plugin. Up to
0.2.0 every plugin shared the project's version, and those releases are tagged `v<version>`.

| Platform | Formats | Built by | Output |
|---|---|---|---|
| macOS 11+, universal | AU, VST3, standalone app | `tools/release/mac.sh`, locally | `dist/<plugin>-<version>-mac.pkg` per plugin |
| Windows 10+, x64 | VST3, standalone app | `.github/workflows/release.yml` (GitHub Actions; the TR-909, TR-808, Virus C, QuadraVerb GT, SH-101, RAT, Xpander, Bass Station Rack, MS-20, QuadraVerb, Drumulator, M1, HR-16, HR-16:B, TR-606, Minimoog, Pro-One, SP-12, QuadraVerb 2, Proteus/1 XR, Matrix-1000, Vortex, BBE 362, 3630, LA-2A, TR-707, H3000, RY30 and R-100 with clang-cl) | `<plugin>-<version>-windows.zip` per plugin, the run's artifact |
| Linux x64: Ubuntu 22.04, Debian 12, Fedora 36 or newer (glibc 2.35) | VST3, LV2, standalone app | `.github/workflows/release.yml` (its linux job: Ubuntu 22.04, clang) | `<plugin>-<version>-linux.tar.gz` per plugin (`tools/release/linux.sh`), the run's artifact `linux-<plugin>` |

All three include `LICENSE.txt` (the AGPLv3, which must go with every copy) and `NOTICES.txt` (JUCE and the libraries in it, MAME's uCOM-4, uPD7810, MCS-48, MCS-51, ADSP-21xx, 6809, TMS32010, MN1880, 6800/6801, HD61602, Z80, Z80 CTC, Z80 SIO, NEC V30, HD44780 and Proteus sound chip, Moira, the dsp56300 emulator with the GPLv3's text, asmjit, JetBrains Mono, IBM Plex Mono, Michroma, Liberation Sans, URW's Nimbus Sans and P052). The Mac installer puts the
AU and VST3 in `/Library/Audio/Plug-Ins` and the app in `/Applications`; the Windows zip has a
readme (`windows-readme.txt`) that says where the VST3 goes, and the Linux archive one
(`linux-readme.txt`) that says where the VST3 and LV2 go.

## Making one

1. Set each released plugin's version in its `machines/<id>/machine.cmake` (`lemus_plugin(...
   VERSION x.y.z)`). Sessions record it (`savedBy`), and the update check compares it with the
   website's for that plugin.
2. Run the checks: each released plugin's (`lemustest_tb303`, `lemustest_tr909`; with
   `--no-skips` a check left out for want of a ROM fails), `lemustest_instrument` and each released
   machine's own (`tb303plugintest`, `tr909plugintest`), with the private folder in place, and
   `auval -v aumu R303 Lmus` / `auval -v aumu R909 Lmus` on the installed AUs (each
   plugin's code is in its `machine.cmake`). Each released plugin passes every check in `common_gotchas.md`, and its open cards in the Bugs column of the private roadmap
   board go to the maintainer: it doesn't ship with one unless they say so. There are no manual DAW
   checks before a release.
3. macOS: `tools/release/mac.sh` with `LEMUS_MACHINES` set to the released machines
   (`LEMUS_MACHINES="tb303;tr808"`) and `LEMUS_SIGN_APP`, `LEMUS_SIGN_INSTALLER` and
   `LEMUS_NOTARY_PROFILE` set (see the script). Without the signing settings it builds an unsigned
   package for testing.
4. Windows and Linux: run the workflow by hand in the private repo
   (`gh workflow run release.yml -R lemus-dev/lemus-build --ref main`), the check before the
   release: it builds and tests every shipping plugin, each in a job of its own. Then tag the
   commit `<plugin>-v<version>` for each released plugin. A tag builds only in the public repo,
   where Actions minutes are free (step 5 pushes the tags there), and builds and tests that plugin
   alone; download its zip from the run (artifact `windows-<plugin>`) and its Linux archive
   (artifact `linux-<plugin>`). A tag's run fails if the
   plugin's VERSION isn't the tag's. The workflow's plan job lists the plugins it builds and how.
   Once SignPath is set up (below), the public runs' zips are signed.
5. Publish the release's source to https://github.com/lemus-dev/lemus with the same tags
   (`tools/publish/publish.sh -t ro-mono-303-v0.2.1 -t ro-drums-808-v0.1.0 "..."`): the binaries
   are AGPLv3, so their source must be out when they are.
6. Write what the version changed as a `changes` entry for each plugin in
   `website/src/data/machines.ts` (short lines; the plugin's what's-new window shows them), and
   use the same lines as the release notes. Attach each plugin's installers to a GitHub release of
   its tag, which counts their downloads:

       gh release create ro-mono-303-v<version> -R lemus-dev/lemus --verify-tag --latest \
         --title "ro-mono-303 <version>" --notes "<changes>" dist/ro-mono-303-<version>-*

7. If a released plugin's ROMs or artwork places changed, or a machine ships for the first time,
   run `tools/release/roms-json.sh "<shipping machines>"`: it rewrites
   `website/src/data/roms.json`, what Lemus Plugin Manager checks the ROM folder against.
   Every demo clip is normalised: its peak at -1 dBFS, gain only, no compression or limiting,
   checked on the decoded AAC (2026-12-12).
   Set each released plugin's `release` (version, tag, file names) in
   `website/src/data/machines.ts` and run
   `npm run deploy` in `website/`. That publishes the download links (to the GitHub release's
   files) and `latest.json`, so it's the last step: every open plugin window shows the new version
   within a day, and pops up what's new in it. The site builds `latest.json` from the same list:

       {"plugins": {"ro-mono-303": {"version": "0.2.0", "url": "https://lemusdev.org/ro-mono-303",
                                    "changes": [{"version": "0.2.0", "notes": ["..."]}]}}}

8. Announce it, once the site has it. The plugins' what's-new window and the GitHub release
   reach users on their own; besides those:
   - KVR: set the product's Windows and macOS versions (kvraudio.com/z/dashboard/lemus).
   - The forum: a post in Announcements on https://lemus.discourse.group, with the changes
     and the plugin's page.
   - X (@lemusdev): a short post with the plugin's page.
   - The mailing list (Kit, the "Lemus releases" form), for a release worth an email.
   - Whoever reported what it fixes: their GitHub issue, forum topic or email.

## Signing on Windows

SignPath Foundation signs the Windows zips for free, as an open-source project: the workflow's run
in the public repo, where the secrets `SIGNPATH_API_TOKEN` and `SIGNPATH_ORGANIZATION_ID` are set,
uploads each zip, an approver approves the request on signpath.io within the hour, and the signed
zip becomes the run's artifact. SignPath's project is `lemus`, its policy `release-signing`, its
artifact configuration `tools/release/signpath.xml`. Tags are signed only while the repo variable
`SIGNPATH_RELEASE_SIGNING` is `on`; without it they stay unsigned, as before. To check the setup
without releasing anything, start the workflow by hand with `sign_test` set to one plugin
(`gh workflow run release.yml -R lemus-dev/lemus -f sign_test=te-comp-2a`): it signs that plugin's
zip with SignPath's test certificate (policy `test-signing`), which Windows doesn't trust, so the
result is never released. Their rules (https://signpath.org/terms):
every signed file's product name is Lemus (`host/version.rc.in`), the site publishes a code signing
policy (`/code-signing`, linked from every page), and the team uses two-factor sign-in on GitHub
and SignPath. The certificate is SignPath Foundation's, so Windows names it as the publisher.

## The update check

`host/Updates.h`. While a plugin's window is open, once a day, the plugin reads `latest.json` from
the website (`LEMUS_SITE`, https://lemusdev.org), sending nothing but the request itself (no query,
no cookies, a fixed `User-Agent: Lemus`), and looks up its own name in it: a plugin the file
doesn't list shows nothing. A newer version shows in the bar and in a what's-new window with the
notes of every version since the installed one: Download, Remind me later (a week) or Skip this
version (until the next). The About box can switch it all off. The test programs never go online.
