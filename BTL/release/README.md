# Frossen bootloader-hex (BTL 1.0)

`btl_Helios_v1.0_271ed26.hex` er BTL 1.0, som den er i marken. App2's postbuild
(`App2/tools/postbuild_app.py`) fletter den med app-hex'en til den samlede hex
`Helios_full_FW<version>_BTL1.0.hex` (#22, PRD §9.61, BTL-013).

| | |
|---|---|
| Kilde | `BTL/SW58403BL.X` på `v1.0` (`271ed26`), bygget med XC32 4.60 |
| Størrelse | 236 613 byte (CRLF, som MPLAB skriver den) |
| SHA-256 | `7afa6b932f48477fd1234100a1f78c7041c9b331cae3e16ad3a9f845e067b11d` |

## Regler

- Filen rettes aldrig. `.gitattributes` holder `*.hex` binær, så linjeskiftene bevares.
- Der ligger præcis én `btl_Helios_v<maj>.<min>_<commit>.hex` her. Postbuild afviser nul eller flere.
- Postbuild afviser en fil med en anden SHA-256 end `FROZEN_BTL_SHA256`. En ny bootloader kræver
  derfor ny fil og ny hash i samme commit.

## Åbent

Filen er frosset fra et lokalt byg (2026-12-04, hjemme-pc'en). Lokale byg er tidligere vist byte for
byte ens med release-filen `SW58403_BL_Ver.1.0.hex` (PRD §11.2, 2026-11-30), men netop denne fil er
ikke sammenlignet med release-filen, som kun ligger på arbejds-pc'en. Sammenlign dér:

```powershell
cd D:\MPLAB\SW58403_Helios
Get-FileHash -Algorithm SHA256 'FW58403_Ver_1.0_Release 25032026\SW58403_BL_Ver.1.0.hex', BTL\release\btl_Helios_v1.0_271ed26.hex
```

Er de to hashes ens, slettes dette afsnit. Er de forskellige, erstattes filen af release-filen, og
hashen i `postbuild_app.py` rettes.
