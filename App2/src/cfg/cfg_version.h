/*
 * cfg_version.h — Configuration Layer: firmwareversion og navnet på bin-filen (#16, FR-1202).
 *
 * Kun data. Navnene er 1.0's defines (App/src/app.h). App2's postbuild (tools/postbuild_app.py)
 * læser dem herfra og danner <binFileName><firmwareVersion>.bin. Versionsteksten bruges i
 * [BOOT]-linjen (FR-1202), i `$8:00;` og i servicestickens kvittering.
 *
 * Kontrakt med BTL 1.0 (FR-1101), som postbuild håndhæver: firmwareVersion er <maj>.<min> med tal,
 * og binFileName er BTL'ens FW_PREFIX. Ellers overser BTL 1.0 filen tavst. Hver define står på
 * én linje med værdien i anførselstegn.
 */
#pragma once

#define binFileName     "FW58403_Ver_"
#define firmwareVersion "2.0"
