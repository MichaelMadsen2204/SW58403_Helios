/*
 * cfg_version.h — Configuration Layer: firmwareversion og navnet på bin-filen (#16, FR-1202).
 *
 * Kun data. Navnene er 1.0's defines (App/src/app.h). App2's postbuild (tools/postbuild_app.py)
 * læser dem herfra. Versionsteksten bruges i [BOOT]-linjen (FR-1202), i `$8:00;` og i
 * servicestickens kvittering.
 *
 * Releasenavnet <binFileName><firmwareVersion>.bin er reserveret til en release (FR-1101): det
 * dannes kun fra et rent commit med tagget v<firmwareVersion>. Alle andre byg hedder
 * <binFileName>0.<antal commits>.bin. [BOOT]-linjen følger samme regel (FR-1202): et testbyg
 * melder "2.0 (test 0.<n> <commit>)" fra den genererede cfg_build_gen.h. `$8:00;` og kvitteringen
 * viser altid firmwareVersion.
 *
 * Kontrakt med BTL 1.0 (FR-1101), som postbuild håndhæver: firmwareVersion er <maj>.<min> med tal,
 * major er ikke 0 (reserveret til testbyg), og binFileName er BTL'ens FW_PREFIX. Ellers overser
 * BTL 1.0 filen tavst. Hver define står på én linje med værdien i anførselstegn.
 */
#pragma once

#define binFileName     "FW58403_Ver_"
#define firmwareVersion "2.0"
