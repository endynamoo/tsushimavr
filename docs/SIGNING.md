# Code signing: the plan

Status: planning (2026-12-21). Nothing here is set up yet.

## Why

One antivirus engine on VirusTotal flags `TsushimaVR.exe` v0.4.0 as `Trojan:Win32/Wacatac.B!ml`, a
machine-learning detection. Microsoft Defender finds nothing in the same file. New, unsigned exes with
no publisher details trip these models, and Windows SmartScreen warns about them too. The launcher now
carries version details (PR #193). A signature is the next step: SmartScreen and the antivirus models
learn to trust a certificate as more signed releases go out.

## The route: SignPath Foundation

[SignPath Foundation](https://signpath.org) signs open-source projects for free. They hold the
certificate, and the publisher on it is "SignPath Foundation", not us. Signing runs on
[SignPath.io](https://signpath.io) from our GitHub Actions release run.

### Their conditions, and where we stand

| Condition ([terms](https://signpath.org/terms)) | Where we stand |
|---|---|
| OSI-approved licence, no proprietary components | ✅ MIT. Third-party parts are open source (THIRD_PARTY_NOTICES.md). |
| Sign only software built from our own source | ✅ We sign only our files (see "What gets signed"), never the ASI loader. |
| Built by a trusted build system from the repo | ✅ since PR #194: the "Release (draft)" run on GitHub-hosted machines. |
| Actively maintained, already released in the form to be signed | ✅ releases since 2026-12-04. |
| Code signing policy page, linked from the home and download pages | ❌ to write: `docs/CODE-SIGNING-POLICY.md`, linked from the README and every release. |
| Team roles named on that page; MFA for everyone (GitHub and SignPath) | ❌ the owner turns on two-factor login on GitHub; roles below. |
| Each signing approved by a person | Built into the flow: the owner approves each release on SignPath. |
| No malware or hacking tools; system changes announced; an uninstaller | ⚠️ See "Risks". We have an uninstaller, and the launcher says what it changes. |
| Product name and version in every signed binary | ✅ `TsushimaVR.exe` (PR #193). ❌ `tsushimavr.asi` needs a VERSIONINFO too. |

They decide at their discretion and can revoke.

### Roles with one maintainer

The terms ask for authors (may change the code without review), reviewers and approvers (approve each
signing). Other single-maintainer projects on SignPath name one person in every role and say the roles
split when more people join. Their terms don't say outright that this is allowed, so **we ask SignPath
when we apply.** Our case: every change goes through a pull request with a recorded security review
(Sentinel's review gate), and Claude Code writes code but can't merge, release or approve a signing.

## What gets signed

Our own binaries and scripts in the release, every release:

- `TsushimaVR.exe`: the launcher and installer.
- `tsushimavr.asi`: the mod itself (a DLL).
- `TsushimaVR-uninstall.ps1`: PowerShell scripts take Authenticode signatures, and a signed uninstaller
  is a plus for the "system changes" condition. The `.bat` files can't be signed.

Not signed: `d3d12.dll`, the [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader)
(third-party, downloaded pinned by hash); the zip itself (`SHA256SUMS.txt` covers it).

## Every release, once it's set up

1. The owner starts "Release (draft)" with the tag, as now.
2. GitHub builds and runs every self-test (`tools/dev_release.ps1`), as now.
3. The unsigned files are uploaded as an artifact, and SignPath's GitHub action submits them.
4. **The owner approves the request on SignPath** (one click; SignPath emails).
5. The signed files come back; the run packs the zip with them, writes `SHA256SUMS.txt` and makes
   the draft release.
6. The owner tests that zip in the headset and publishes it, as now.

The certificate doesn't change between releases, so there's nothing to renew or pay for per release.

## Changes on our side

1. **`tsushimavr.asi` VERSIONINFO**: product name and version, as the launcher got in PR #193.
2. **Split `dev_release.ps1` into build and package**, so signing fits between them. The zip is made
   from the signed files, never signed after zipping. Local releases keep working unsigned.
3. **`release.yml`**: upload the unsigned files, call `signpath/github-action-submit-signing-request`
   (pinned by SHA, like our other actions), wait for the signed artifact, then package. The API token
   lives in a GitHub Actions secret that only the release job sees.
4. **`.signpath/artifact-configurations/default.xml`**: which files in the artifact SignPath signs
   (the three above), so nothing else can slip in.
5. **`docs/CODE-SIGNING-POLICY.md`**: the page SignPath requires (draft below), linked from the README
   and the release notes template.
6. **A setting for the update check.** Today the launcher asks GitHub for releases every time it
   opens; only the `--no-update-check` command line turns that off. Add a tickbox under Settings
   (on by default), so the privacy policy below can point at it.
7. **Verify signatures in CI**: after signing, check each file with `Get-AuthenticodeSignature`, and
   fail the release if any is unsigned or signed by someone else.

## The owner's one-time steps

1. Turn on two-factor login on GitHub (Settings, Password and authentication).
2. Apply on [signpath.org](https://signpath.org) with the repo, the policy page and the roles question
   above.
3. Once accepted: make the SignPath account (with MFA), link GitHub as the trusted build system, and
   create the API token. Put the token in the repo's Actions secrets yourself. Claude never handles it.

## Risks

- **"Hacking tools."** The mod loads into another program (the game) through a proxy DLL and hooks
  its rendering. That's normal for game mods, and the mod is a VR conversion of a game the player
  owns, with no online play (Legends' online code is always bypassed). We say this plainly in the
  application. If SignPath says no, the fallback is a paid certificate (below).
- **Approval delay.** Each release waits for the owner's click on SignPath. We release at the end of
  the day anyway.
- **Revocation.** SignPath can revoke. Unsigned local builds still work for development.

## Fallback: a paid certificate

If SignPath Foundation declines, an individual-validated certificate (or Azure Trusted Signing, where
it's open to individuals) puts our own name on the signature. It costs money every year and needs a
key held in a hardware token or a cloud HSM. Not needed unless SignPath says no.

## Draft: docs/CODE-SIGNING-POLICY.md

> **Code signing policy**
>
> Free code signing provided by [SignPath.io](https://signpath.io), certificate by
> [SignPath Foundation](https://signpath.org).
>
> Signed files: `TsushimaVR.exe`, `tsushimavr.asi` and `TsushimaVR-uninstall.ps1` in each release on
> [GitHub](https://github.com/endynamoo/tsushimavr/releases). They're built from this repository's
> source by GitHub Actions; each signing is approved by a person.
>
> **Team roles**
> - Committers and reviewers: [endynamoo](https://github.com/endynamoo)
> - Approvers: [endynamoo](https://github.com/endynamoo)
>
> **Privacy policy.** This program will not transfer any information to other networked systems
> unless specifically requested by the user or the person installing or operating it, with one
> exception: when it opens, the launcher asks GitHub for the list of this repository's releases, to
> offer updates. That request carries no personal or usage data. Turn it off with the "Check for
> updates when the launcher opens" setting.
