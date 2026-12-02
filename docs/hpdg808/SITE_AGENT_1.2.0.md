# HPDG 808 1.2.0 - website agent handoff

INTERNAL: publication instructions. Do not publish this file or VERIFICATION_1.2.0.md. Customer-facing materials:
SITE_PAGE_1.2.0.md (page update), SITE_PAGE.md (the full page copy from 1.1.0), RELEASE.txt, GUIDE_EN.html and the
screenshots in images/.

## Update 1.1.0 -> 1.2.0 (the page is live at https://hamloprod.org/en/vst/hpdg808)

1. Take `HPDG808_Setup_1.2.0.exe` from this package and check its size and SHA-256 against release.json.
2. Upload it to bucket `hamloprod-private` at `hpdg808/HPDG808_Setup_1.2.0.exe`. Keep the 1.1.0 file until the new
   download is verified; do not touch anything under `hpdg/`.
3. Point the HPDG 808 release record at release.json 1.2.0 (version, title, notes, objectKey, sha256, size).
4. Update the page from SITE_PAGE_1.2.0.md and replace the screenshots from `images/`.
5. Verify: download from the page, size and SHA-256 match, the installer shows "HPDG 808 1.2.0".
6. Existing HPDG 808 owners: the owner decides whether 1.2.0 is free for them and whether they get an email. Send
   nothing before the owner approves the text.

## Contents

- `HPDG808_Setup_1.2.0.exe` - Windows 10/11 x64: VST3 to `C:\Program Files\Common Files\VST3\HPDG 808.vst3`, the
  Standalone to `C:\Program Files\HamloProd\HPDG 808`, Start-menu entries, the VC++ Runtime when missing. No activation.
- `HPDG808_Setup_1.2.0.exe.sha256`, `release.json`, `SHA256SUMS.txt`.
- `RELEASE.txt` (also shown by the installer), `GUIDE_EN.html`, `SITE_PAGE.md`, `SITE_PAGE_1.2.0.md`, `images/`.
