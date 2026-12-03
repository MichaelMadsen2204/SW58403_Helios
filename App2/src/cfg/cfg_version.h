/*
 * cfg_version.h — Configuration Layer: firmwareversion og navnet på bin-filen (#16, FR-1202).
 *
 * Kun data. Navnene er 1.0's defines (App/src/app.h), så App2's postbuild kan læse dem på samme
 * måde som 1.0's postbuild.cmd: <binFileName><firmwareVersion>.bin. Postbuild-delen følger med
 * opfølgningen på #16. Versionsteksten bruges i [BOOT]-linjen (FR-1202), i `$8:00;` og i
 * servicestickens kvittering.
 */
#pragma once

#define binFileName     "FW58403_Ver_"
#define firmwareVersion "2.0"
