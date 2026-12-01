#!/usr/bin/env python3
"""
check_layering.py — §1-lagdeling: opadgående kald og lag-spring (CONVENTIONS 0.25, hul D).

HELIOS-PORT (#6). Kopieret fra D333 `SW_U3_REBUILD/tools/` @ fe1787d og parametriseret til
`App2/src`. Historikken nedenfor (issue-numre, filnavne som app_ir.c, definitions.h:87) er
D333's og forklarer reglernes oprindelse; reglerne selv gælder Helios via CONVENTIONS.md §1.

HVORFOR DEN FINDES. Harmonys genererede `definitions.h` slutter sin include-blok med
`#include "app.h"` (definitions.h:87). Elleve drivere i drv/ inkluderer definitions.h for at nå
en PLIB, og får derfor Application Layer-headeren med TRANSITIVT. Filen ejes af MCC (CLAUDE.md
§2), så inkluderet kan ikke fjernes lokalt.

Konsekvensen er den farlige del: et `AppXxx_`-kald fra en driver er stadig et §1-brud, men
compileren fanger det ikke længere — erklæringen ER i scope, så koden oversætter rent. Før hul D
blev skrevet ind i CONVENTIONS §7 var den eneste tilbageværende spærre at en reviewer opdagede
det i hånden. Denne guard gør spærren maskinel. Uden den er §7's afsnit en regel uden
håndhævelse — præcis det hul B (0.24) fastslog rådner.

TO SLAGS BRUD, begge FEJL siden #335 — men med forskellige lovlige veje ud:

  * OPADGÅENDE kald (drv→svc/cfg/app/gui, svc→app/gui, cfg→app/gui, app→gui)  -> FEJL
    (drv→cfg tilføjet i Helios #6: §1 siger, at Hardware Layer ingen af de øvrige lag kender.)
    Utvetydigt §1-brud. Der er nul af dem i koden, så enhver rød kørsel er en ny regression.
    Den ENESTE vej ud er at vende afhængigheden (callback/getter) eller flytte logikken.

  * NEDADGÅENDE LAG-SPRING (gui→svc/drv, app→drv) uden om det mellemliggende lag  -> FEJL
    Også et §1-brud. To lovlige veje ud: det mellemliggende lag (et servicelag), eller en
    `// CONVENTION-EXCEPTION:`-markør under én af §1's to navngivne undtagelser (0.26
    peer-driver-wiring, 0.27 eksklusiv driver-ejerskab) — hvis og kun hvis dens krav holder.
    Historik: fra 0.25 (#264) til #335 var denne tier en ADVARSEL med rc=0, fordi der var arvede
    tilfælde ingen havde besluttet (app_ir.c, app_testcmd.c), og en guard der altid er rød bliver
    ignoreret og fanger så heller ikke det næste ægte fund. app_ir's fire blev afklaret i #264
    (0.26 + 0.27); app_testcmd's fem i #265, da UART1 fik én ejer (drv_uart1, bevogtet af
    check_uart_contract.py) og 0.27's krav 2 dermed holdt. Med tieren tom blev den eskaleret til
    FEJL (#335): en advarsel ingen læser er præcis det tavse råd guarden findes for at forhindre.

    Lag-spring nedad — og KUN de — honorerer en `// CONVENTION-EXCEPTION:`-markør ved kaldet
    (§1's "Peer-driver-wiring via App-laget" 0.26, og "Eksklusiv driver-ejerskab i App-laget"
    0.27). Et opadgående kald kan aldrig ties med en kommentar: kunne det, ville guardens skarpe
    kant være valgfri, og hul D's spærre ville afhænge af at ingen skriver den forkerte
    kommentar. Undtagne kald tælles og NAVNGIVES i udgangen, så et dæmpet brud aldrig bliver
    et usynligt brud.

    Markøren skal NAVNGIVE sin undtagelsestype, for de to typer har forskellige krav:
      - "eksklusiv driver-ejerskab" (0.27): driveren får én ejer, og 0.27's krav 1 HÅNDHÆVES som
        FEJL — har driveren mere end én forbruger i app/ eller svc/, MARKERET ELLER EJ, er der
        arbitrering at udføre, og kravet er et servicelag, ikke endnu en markør. Det er det ene
        af de seks krav der kan rådne tavst; de øvrige fem holdes af review. (#279: før talte
        guarden kun markerede forbrugere, så en umarkeret anden forbruger gav blot en advarsel —
        præcis det tavse råd krav 1 skal forhindre.)
      - "peer-driver-wiring" (0.26): App overdrager en funktionspeger mellem to drivere. Det
        mønster har intet enkelt-forbruger-krav, så disse kald tælles IKKE under krav 1 (#279:
        før gjorde de, så en anden legitim I²C-guard-wiring ville fejle med forkert begrundelse).
      - Ingen af delene: FEJL. En markør uden kendt type kan ikke få sine krav tjekket, og en
        undtagelse der dæmper uden at sige hvilken regel den hviler på, er ingen undtagelse.

    Guardens egen korrekthed bevises af tools/test_check_layering.py (ctest
    check_layering_selftest), der kører den mod syntetiske træer — én mutation pr. test.

HVAD DEN IKKE KAN. Den ser kald og direkte includes, ikke funktionspegere: gemmes et
App-funktionskald i en callback som en driver kalder, er der intet `App`-præfiks at matche på.
Callback-registrering er netop den LOVLIGE måde at vende afhængigheden på (app_ir.c's
AppIr_Handler_t), så det er ikke et hul der kan lukkes med grep — kun review ser forskel på en
lovlig invertering og en smuglet opadgående afhængighed.

FALSKE POSITIVER, og hvad der gøres ved dem:
  * Kommentarer og strenge fjernes FØR match. Uden det giver tre kommentarer i gui/ (der citerer
    SvcVolume_Get, SvcVolume_SetToZero og SvcVolume_Restore i prosa) falske lag-spring. Denne
    kodebase citerer funktionsnavne i kommentarer overalt — strippen er ikke valgfri.
  * Præfikset skal følges af <Modul>_, altså `App` + stort bogstav + ... + '_'. Uden det matcher
    `ApplyLockGateCore` (en static hjælper i svc_dac.c) som et "App"-kald. Alle rigtige API'er
    hedder DrvTime_NowMs, SvcUsb_Tick, AppFan_IsError — mønsteret er sikkert.

UNDTAGELSER, alle med hjemmel i CONVENTIONS §1:
  * De TVÆRGÅENDE PRIMITIVER (DrvTime_, DrvDbglog_) må kaldes fra Hardware, Service og
    Application Layer samt app.c uden at være et lag-spring.
  * DrvDbglog_ fra GUI er derimod udtrykkeligt FORBUDT i §1 ("ikke fra GUI") og er derfor en
    FEJL, ikke en advarsel. Det er den ene primitiv-regel der har en skarp kant.
  * app.c er KOMPOSITIONSRODEN og er fritaget for app→gui-reglen. Den wirer GUI-modulerne og
    driver deres tick (27 kaldsteder: GuiBridge_Init, GuiActionScreen_Tick, ...). Det er den
    etablerede arkitektur, ikke et brud. Fritagelsen gælder KUN app.c og KUN opad mod Gui —
    ethvert modul i app/ er fuldt omfattet, så et GuiXxx_-kald fra app_audio_ctrl.c er stadig
    en fejl.
  * main.c (programindgangen) scannes med samme regler siden #321: den kalder
    APP_WatchdogEnableEarly før SYS_Initialize, og et fremtidigt Drv-/Svc-kald derfra skal ses.
  * `<Modul>_Init()` fra rodfilerne er IKKE undtaget (0.41, #381): et DrvX_Init() fra app.c er et
    lag-spring som ethvert andet Drv-kald — driveren initialiseres af den service der ejer den,
    eller bærer en 0.27-markør. §1 sagde indtil 0.41 det modsatte; teksten blev rettet ind efter
    guarden, fordi en driver uden service-ejer er præcis den situation 0.27 skal fange.

src/config/ er UDE af scope: MCC/Legato-ejet (CLAUDE.md §2).

Brug:  python3 tools/check_layering.py [<src-dir>]     (default: App2/src; selvtesten giver
       sin egen syntetiske mappe)
Exit:  0 = ingen §1-brud (opadgående kald/includes, umarkerede lag-spring, ugyldige markører,
       krav 1-brud), 1 = ellers. Siden #335 er der ingen advarsels-tier.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"          # App2/src

# Lagmapper under App2/src/. config/ er MCC-ejet og scannes ikke.
LAYER_DIRS = ("gui", "app", "cfg", "svc", "drv")

# Kompositionsroden. Ligger i src-roden, ikke i en lagmappe; behandles som Application Layer.
# main.c (#321): programindgangen kalder APP_WatchdogEnableEarly før SYS_Initialize og er dermed
# den eneste håndskrevne kode uden for kompositionsroden der kalder ind i lagene. Uden den i scope
# ville et Drv-kald derfra være usynligt for guarden. Samme regler som app.c (Drv-kald = lag-spring).
ROOT_FILES = ("app.c", "app.h", "main.c")

# Opadgående kald — utvetydigt §1-brud. Nøgle = kaldende lag, værdi = forbudte målpræfikser.
FORBIDDEN_UP = {
    "drv": {"Svc", "Cfg", "App", "Gui"},   # §1: Hardware Layer kender ingen af de øvrige lag

    "svc": {"App", "Gui"},
    "cfg": {"App", "Gui"},
    "app": {"Gui"},
}

# Nedadgående lag-spring — også §1-brud (FEJL siden #335), med markør som lovlig vej. Se docstring.
SKIP_DOWN = {
    "gui": {"Svc", "Drv"},
    "app": {"Drv"},
}

# Tværgående primitiver (§1): fritaget for lag-spring-advarslen.
PRIMITIVES = ("DrvTime_", "DrvDbglog_")

# §1: den diagnostiske udgang må udtrykkeligt IKKE kaldes fra GUI.
GUI_FORBIDDEN_PRIMITIVE = "DrvDbglog_"

# §12's inline-undtagelse. Honoreres KUN for lag-spring nedad — et opadgående kald kan aldrig
# ties med en kommentar, ellers ville guardens skarpe kant være valgfri.
# Markøren skal stå i kommentarblokken umiddelbart over kaldet, inden for dette vindue.
EXCEPTION_MARKER = "CONVENTION-EXCEPTION:"
EXCEPTION_LOOKBACK_LINES = 6

# De to §1-undtagelsestyper for lag-spring nedad. Markørteksten (fra markøren frem til kaldet)
# skal indeholde én af nøglefraserne, case-insensitivt. Kun "exclusive" bærer krav 1. Se docstring.
EXCEPTION_KINDS = (
    ("eksklusiv driver-ejerskab", "exclusive"),   # CONVENTIONS §1 0.27
    ("peer-driver-wiring", "peer"),               # CONVENTIONS §1 0.26
)

# Lag hvis Drv-kald tæller som "forbruger" under 0.27's krav 1 ("præcis én forbruger"). gui/ er
# ikke med: et gui→drv-kald er et lag-spring i sig selv og fanges som sådan (FEJL, #335).
CONSUMER_LAYERS = ("app", "svc")

# <Præfiks><Modul>_<Funktion>( — modul-delen med '_' er det der udelukker ApplyLockGateCore.
CALL = re.compile(r"\b(Gui|App|Cfg|Svc|Drv)([A-Z][A-Za-z0-9]*_[A-Za-z0-9_]*)\s*\(")

# Direkte kryds-lags-include: #include "app/app_fan.h" ELLER fladt #include "app_fan.h".
# Matches på RÅ tekst (strengen ville ellers være strippet). Transitive includes via
# definitions.h er netop det vi IKKE kan se — og som er hele grunden til at kald-tjekket findes.
#
# HELIOS (#6 review): host-byget har alle lagmapper på include-stien (CMakeLists.txt,
# add_unity_test), så den flade form oversætter lige så rent som "app/app_fan.h". Laget læses da
# af mappen, hvis der er en, og ellers af filnavnets præfiks (app_*.h, app.h, cfg_*.h ...).
# Filer uden lag-præfiks (definitions.h, unity.h, stdint.h) er ikke kryds-lags-includes.
# Den bare form er desuden et §7-brud i sig selv, også nedad: target finder den ikke. Den er kun
# lovlig, når headeren ligger i samme mappe som den, der inkluderer (samme lag, eller src-roden).
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', re.MULTILINE)
INCLUDE_FLAT_LAYER = re.compile(r"^(gui|app|cfg|svc|drv)(?:_[^/]*)?\.h$")

INCLUDE_LAYER_PREFIX = {"gui": "Gui", "app": "App", "cfg": "Cfg", "svc": "Svc", "drv": "Drv"}


def include_layer(path):
    """Laget (nøgle i INCLUDE_LAYER_PREFIX) som en include-sti peger ind i, eller None."""
    if "/" in path:
        top = path.split("/", 1)[0]
        return top if top in INCLUDE_LAYER_PREFIX else None
    m = INCLUDE_FLAT_LAYER.match(path)
    return m.group(1) if m else None


def strip_comments_and_strings(text):
    """Erstat kommentarer, streng- og tegn-literaler med mellemrum.

    Linjeskift bevares, så linjenumre i fund passer med filen. Se docstring: uden dette
    giver prosa-citater af funktionsnavne falske fund.
    """
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", text[i:j]))
            i = j
        elif c == "/" and nxt == "/":
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif c in "\"'":
            quote = c
            j = i + 1
            while j < n:
                if text[j] == "\\":
                    j += 2
                    continue
                if text[j] == quote:
                    j += 1
                    break
                if text[j] == "\n":      # uafsluttet literal — giv ikke resten af filen væk
                    break
                j += 1
            out.append(re.sub(r"[^\n]", " ", text[i:j]))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def exception_marker_kind(raw_lines, line):
    """Undtagelsestypen for en CONVENTION-EXCEPTION-markør lige over kaldet på linje `line`
    (1-indekseret): "exclusive" / "peer" / "unknown" — eller None hvis der ingen markør er.

    Slår op i RÅ tekst: markøren er en kommentar, og kommentarer er strippet ud af den tekst
    fundene matches i. Vinduet er bevidst kort — markøren skal stå ved kaldet, ikke et vilkårligt
    sted i filen, ellers ville én markør i toppen dæmpe hele filen. Typen søges i teksten fra
    markørlinjen frem til kaldet, så en markør der fortsætter på næste linje stadig genkendes.
    """
    lo = max(0, line - 1 - EXCEPTION_LOOKBACK_LINES)
    hi = min(line, len(raw_lines))
    marker_at = None
    for i in range(lo, hi):
        if EXCEPTION_MARKER in raw_lines[i]:
            marker_at = i          # sidste markør i vinduet er den der hører til kaldet
    if marker_at is None:
        return None
    text = " ".join(raw_lines[marker_at:hi]).lower()
    for phrase, kind in EXCEPTION_KINDS:
        if phrase in text:
            return kind
    return "unknown"


def sources(src):
    """(lag, sti, er_kompositionsrod) for hver håndskreven kilde i scope under `src`."""
    for layer in LAYER_DIRS:
        d = src / layer
        if not d.is_dir():
            continue
        for p in sorted(d.rglob("*")):
            if p.suffix in (".c", ".h") and p.is_file():
                yield layer, p, False
    for name in ROOT_FILES:
        p = src / name
        if p.is_file():
            yield "app", p, True


def main(argv):
    src = Path(argv[1]).resolve() if len(argv) > 1 else SRC
    if not src.is_dir():
        print(f"FEJL: {src} findes ikke", file=sys.stderr)
        return 1

    errors, exempted, scanned = [], [], 0
    upward = 0   # antal opadgående fejl (hul D-teksten gælder kun dem)
    exclusive_owners = {}   # Drv-modul med eksklusiv-markør -> sæt af filer der bærer markøren
    drv_consumers = {}      # Drv-modul -> sæt af app-/svc-filer der kalder det, MARKERET ELLER EJ

    for layer, path, is_root in sources(src):
        scanned += 1
        rel = path.relative_to(src).as_posix()
        raw = path.read_text(encoding="utf-8", errors="replace")
        raw_lines = raw.splitlines()
        body = strip_comments_and_strings(raw)

        up = FORBIDDEN_UP.get(layer, set())
        if is_root:
            up = up - {"Gui"}          # kompositionsroden wirer GUI — se docstring
        skip = SKIP_DOWN.get(layer, set())

        for m in CALL.finditer(body):
            prefix, rest = m.group(1), m.group(2)
            name = prefix + rest
            line = body.count("\n", 0, m.start()) + 1
            module = prefix + rest.split("_", 1)[0]   # DrvIrRc5_GetCommand -> DrvIrRc5

            # Krav 1-tælling (0.27) sker FØR tier-afgørelsen og uanset markør: det er netop den
            # umarkerede forbruger der ellers slipper igennem (#279). Primitiverne har ingen ejer.
            if (layer in CONSUMER_LAYERS and prefix == "Drv"
                    and not name.startswith(PRIMITIVES)):
                drv_consumers.setdefault(module, set()).add(rel)

            if prefix in up:
                upward += 1
                errors.append((rel, line,
                    f"FEJL      {rel}:{line}  {name}() — {layer}/ kalder OPAD i {prefix}-laget. "
                    f"§1: et lag må aldrig kalde opad. Vend afhængigheden om (callback/getter "
                    f"som det højere lag kalder), eller flyt logikken derhen hvor den hører til."
                ))
            elif prefix in skip:
                if layer == "gui" and name.startswith(GUI_FORBIDDEN_PRIMITIVE):
                    upward += 1
                    errors.append((rel, line,
                        f"FEJL      {rel}:{line}  {name}() — den diagnostiske udgang må "
                        f"udtrykkeligt IKKE kaldes fra GUI (§1). Log fra det lag der ejer "
                        f"beslutningen i stedet."
                    ))
                elif not name.startswith(PRIMITIVES):
                    kind = exception_marker_kind(raw_lines, line)
                    if kind == "unknown":
                        errors.append((rel, line,
                            f"FEJL      {rel}:{line}  {name}() — CONVENTION-EXCEPTION med ukendt "
                            f"undtagelsestype. §1 kender kun 'eksklusiv driver-ejerskab' (0.27) og "
                            f"'peer-driver-wiring' (0.26) for lag-spring nedad; navngiv typen, "
                            f"ellers kan dens krav ikke tjekkes."
                        ))
                    elif kind is not None:
                        exempted.append(f"{rel}:{line} {name}()")
                        if kind == "exclusive":
                            exclusive_owners.setdefault(module, set()).add(rel)
                        # "peer": ingen ejer-registrering — 0.26 har intet enkelt-forbruger-krav.
                    else:
                        errors.append((rel, line,
                            f"FEJL      {rel}:{line}  {name}() — {layer}/ springer et lag over ned i "
                            f"{prefix}-laget uden markør (§1, #335). To lovlige veje: gå gennem det "
                            f"mellemliggende lag (servicelag), eller — KUN hvis alle krav holder — "
                            f"markér kaldet med CONVENTION-EXCEPTION under 'eksklusiv "
                            f"driver-ejerskab' (0.27) eller 'peer-driver-wiring' (0.26)."
                        ))

        own_dir = None if is_root else layer
        for m in INCLUDE.finditer(raw):
            inc_path = m.group(1)
            inc_layer = include_layer(inc_path)
            inc_prefix = INCLUDE_LAYER_PREFIX.get(inc_layer)
            line = raw.count("\n", 0, m.start()) + 1
            if inc_prefix in up:
                upward += 1
                errors.append((rel, line,
                    f"FEJL      {rel}:{line}  #include \"{inc_path}\" — {layer}/ inkluderer et "
                    f"HØJERE lags header ({inc_prefix}). §1-brud allerede ved include'en, uanset "
                    f"om der kaldes noget endnu."
                ))
            elif (inc_layer and "/" not in inc_path and inc_layer != own_dir
                    and not (path.parent / inc_path).is_file()):
                # §7: quote-include søger kildefilens egen mappe og -I-stierne. Target har kun
                # ../src (+ config/default), så en bar header fra et andet lag findes ikke dér.
                errors.append((rel, line,
                    f"FEJL      {rel}:{line}  #include \"{inc_path}\" — bar kryds-lags-include. "
                    f"§7: skriv lagmappen med (\"{inc_layer}/{inc_path}\"). Target-buildets "
                    f"include-sti er kun ../src, så den bare form bygger ikke på target."
                ))

    # Krav 1 (0.27): undtagelsen hviler på at driveren har ÉN forbruger. Får den to — med eller
    # uden markør, i app/ eller svc/ — er der arbitrering at udføre, og så er kravet et
    # servicelag, ikke endnu en markør. Dette er det ene af de seks krav der kan rådne tavst, så
    # det er guardens og ikke reviewets.
    for module, owners in sorted(exclusive_owners.items()):
        files = drv_consumers.get(module, set()) | owners
        if len(files) > 1:
            errors.append((module, 0,
                f"FEJL      {module}_* er undtaget i App-laget (eksklusiv driver-ejerskab), men "
                f"har {len(files)} forbrugere: {', '.join(sorted(files))}. §1's krav 1 og 6: ved "
                f"forbruger nummer to falder undtagelsen, og driveren skal have et servicelag."
            ))

    for _, _, e in sorted(errors):
        print(e, file=sys.stderr)

    if errors:
        print(f"\n{len(errors)} §1-fejl.", file=sys.stderr)
        if upward:
            print(
                f"Heraf {upward} opadgående. Bemærk at compileren IKKE fanger dem i drivere: "
                f"definitions.h:87 inkluderer app.h, så App-erklæringer er i scope overalt "
                f"(CONVENTIONS §7, hul D). Guarden er den eneste maskinelle spærre.",
                file=sys.stderr,
            )
        return 1

    # Undtagelser tælles og NAVNGIVES altid. Et dæmpet brud der ikke kan ses er et brud der er
    # væk — og §12 siger at bruges undtagelsen mere end én gang, mangler der en regel.
    if exempted:
        print(f"UNDTAGET  {len(exempted)} lag-spring med CONVENTION-EXCEPTION (§1): "
              + ", ".join(exempted))

    print(f"check_layering: OK — {scanned} håndskrevne kilder, ingen §1-brud.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
