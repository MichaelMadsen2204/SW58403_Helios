/*
 * helios_rig.ino — bænkrig til Helios 2.0 (BNK-01, BNK-02, #51 fund 3).
 *
 * Tilpasset fra D333's tools/bench/arduino/rc5_sender/rc5_sender.ino (HIL-001). Samme RC5-system
 * (0x10, FR-700) og samme frame-kode. Nyt: to IR-LED'er (front og bag), kommando 21 til race-testen
 * og en lytter på Helios' TX, der måler vækketiden med micros() uden USB-jitter.
 *
 * Hardware (Arduino Mega2560, 5 V):
 *   pin 9 (OC2B) = fælles 36 kHz-bærer. Den driver begge LED-anoder, hver gennem sin egen 150 ohm.
 *   pin 5  -> katode på front-LED'en (peg mod frontmodtageren)
 *   pin 6  -> katode på bag-LED'en (peg mod bagpanelets modtager)
 *            Valgt = OUTPUT LOW. Fravalgt = INPUT (høj impedans), så LED'en ikke får 5 V i
 *            spærreretningen, mens bæreren er lav. Kun én LED ad gangen: højst ca. 25 mA pr. pin.
 *            Testen "forkert kilde ignoreres" kræver, at LED'erne er skærmet fra hinandens modtager.
 *   pin 7  -> 12V-link-indgangens tip (5 V er nok, Michael 2026-12-04), GND -> hylster.
 *   pin 19 (RX1) <- Helios UART1 TX (115200), parallelt med FTDI'en. Kun GND og RX.
 *            pin 18 (TX1) må IKKE forbindes. 3,3 V ligger tæt på AVR's VIH (0,6 x 5 V = 3,0 V).
 *            Er lytningen ustabil, skal der en 74HCT-buffer ind.
 *   Brug ikke D20/D21 (faste pull-ups til 5 V, HIL-008).
 *
 * Seriel 115200 til pc'en. Kommandoer er ét tegn. Bytes uden for 0x21-0x7E ignoreres (HIL-010).
 *   1  = kommando 12  (tænd/sluk-toggle)   ny toggle-bit
 *   3  = kommando 123 (diskret tænd)       ny toggle-bit
 *   4  = kommando 124 (diskret sluk)       ny toggle-bit
 *   m  = kommando 21  (Monitor, ingen funktion i Helios, §9.26) ny toggle-bit
 *   r  = gentag sidste frame med SAMME toggle-bit (holdt tast, gentagelse ved IR-tab, HIL-004)
 *   t  = vend toggle-bitten uden at sende
 *   x  = kommando 12 med fremmed system (0x05). Skal ignoreres
 *   F  = vælg front-LED (standard efter reset)
 *   B  = vælg bag-LED
 *   L  = link aktiv (pin 7 høj)
 *   l  = link inaktiv (pin 7 lav)
 *   p  = link-puls: aktiv i 2 s, derefter inaktiv
 *   Z  = race-forsøg (#51 fund 3): tilfældig ventetid 0-20 ms, kommando 21, og tiden fra framens
 *        slutning til starten af Helios' linje "[STBY] vaagen" måles på RX1
 *   ?  = hjælp
 *
 * Svarlinjer til scriptet har fast præfiks "#":
 *   #READY helios_rig seed=<n>          ved start (match uforankret, HIL-010)
 *   #TX sys=<hex> cmd=<n> T=<0|1> led=<F|B> t=<ms>
 *   #LINK <0|1> t=<ms>
 *   #LED <F|B>
 *   #Z <ventetid_us> <latens_us>        eller  #Z <ventetid_us> TIMEOUT
 *   #ERR <tegn>                          ukendt kommando
 *
 * RC5-frame (14 bit, MSB først): S1=1, S2=felt (1 = kmd 0..63, 0 = kmd 64..127), T=toggle,
 * 5 bit system, 6 bit kommando. Manchester, halv bit = 889 us:
 *   '1' = halvbit uden bærer, derefter halvbit med.
 *   '0' = halvbit med bærer, derefter halvbit uden.
 */

static const uint8_t  RC5_SYSTEM_HELIOS  = 0x10;   /* FR-700, DRV_IR_RC5_SYSTEM_ADDR */
static const uint8_t  RC5_SYSTEM_FOREIGN = 0x05;
static const uint8_t  RC5_CMD_ON_OFF     = 12;
static const uint8_t  RC5_CMD_MONITOR    = 21;     /* APPIRCMD_CMD_MONITOR: vækker, gør intet */
static const uint8_t  RC5_CMD_POWER_ON   = 123;
static const uint8_t  RC5_CMD_POWER_OFF  = 124;
static const uint16_t RC5_HALF_US        = 889;

static const uint8_t  PIN_CARRIER        = 9;      /* OC2B = PH6 */
static const uint8_t  PIN_LED_FRONT      = 5;
static const uint8_t  PIN_LED_REAR       = 6;
static const uint8_t  PIN_LINK           = 7;

static const uint16_t LINK_PULSE_MS      = 2000;
static const uint32_t RACE_DELAY_MAX_US  = 20000;  /* to perioder af gentjekket på 10 ms */
static const uint32_t RACE_TIMEOUT_US    = 1000000;
static const uint32_t DUT_BAUD           = 115200;

static const char     WAKE_LINE[]        = "[STBY] vaagen";

static uint8_t lastSystem  = RC5_SYSTEM_HELIOS;
static uint8_t lastCommand = RC5_CMD_ON_OFF;
static bool    toggleBit   = false;
static bool    ledRear     = false;

/* ===== IR ================================================================== */

static void carrierInit(void)
{
    pinMode(PIN_CARRIER, OUTPUT);
    digitalWrite(PIN_CARRIER, LOW);
    TCCR2A = _BV(WGM21) | _BV(WGM20);            /* fast PWM, TOP = OCR2A (med WGM22) */
    TCCR2B = _BV(WGM22) | _BV(CS21);             /* prescaler 8 -> 2 MHz */
    OCR2A  = 55;                                 /* 2 MHz / 56 = 35,7 kHz */
    OCR2B  = 18;                                 /* ca. 1/3 duty */
}

static inline void carrierOn(void)  { TCCR2A |= _BV(COM2B1); }
static inline void carrierOff(void) { TCCR2A &= ~_BV(COM2B1); PORTH &= ~_BV(PH6); }

static void selectLed(bool rear)
{
    ledRear = rear;
    pinMode(PIN_LED_FRONT, INPUT);               /* begge fra før skiftet */
    pinMode(PIN_LED_REAR,  INPUT);
    uint8_t pin = rear ? PIN_LED_REAR : PIN_LED_FRONT;
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
    Serial.print(F("#LED "));
    Serial.println(rear ? 'B' : 'F');
}

static uint16_t buildFrame(uint8_t system, uint8_t command, bool toggle)
{
    uint16_t f = 1u << 13;                       /* S1 */
    if (command < 64) { f |= 1u << 12; }         /* S2 = felt-bit */
    if (toggle)       { f |= 1u << 11; }
    f |= (uint16_t)(system & 0x1F) << 6;
    f |= (uint16_t)(command & 0x3F);
    return f;
}

/* Blokerer med interrupts slået fra i ca. 25 ms. RX1 kan tabe bytes imens, men Helios er tavs i
 * IDLE, og race-forsøget tømmer RX1 før framen. Returnerer micros() ved framens slutning. */
static uint32_t sendFrame(uint16_t frame)
{
    noInterrupts();
    for (int8_t bit = 13; bit >= 0; bit--)
    {
        bool one = (frame >> bit) & 1u;
        if (one) { carrierOff(); } else { carrierOn(); }
        delayMicroseconds(RC5_HALF_US);
        if (one) { carrierOn(); } else { carrierOff(); }
        delayMicroseconds(RC5_HALF_US);
    }
    carrierOff();
    interrupts();
    return micros();
}

static uint32_t send(uint8_t system, uint8_t command, bool newPress)
{
    if (newPress) { toggleBit = !toggleBit; }
    lastSystem  = system;
    lastCommand = command;
    uint32_t endUs = sendFrame(buildFrame(system, command, toggleBit));
    Serial.print(F("#TX sys="));
    Serial.print(system, HEX);
    Serial.print(F(" cmd="));
    Serial.print(command);
    Serial.print(F(" T="));
    Serial.print(toggleBit ? 1 : 0);
    Serial.print(F(" led="));
    Serial.print(ledRear ? 'B' : 'F');
    Serial.print(F(" t="));
    Serial.println(millis());
    return endUs;
}

/* ===== Link ================================================================ */

static void setLink(bool active)
{
    digitalWrite(PIN_LINK, active ? HIGH : LOW);
    Serial.print(F("#LINK "));
    Serial.print(active ? 1 : 0);
    Serial.print(F(" t="));
    Serial.println(millis());
}

/* ===== Race-forsøg (#51 fund 3) ============================================ */

/* Venter på WAKE_LINE i starten af en linje på RX1. Returnerer micros() ved linjens første tegn,
 * eller 0 ved timeout. Kører i en tæt løkke, så tidsstemplet ligger tæt på ankomsten (RX1's ISR
 * buffrer). */
static uint32_t waitWakeLine(uint32_t fromUs)
{
    uint8_t  pos       = 0;
    bool     lineStart = true;
    uint32_t firstUs   = 0;

    while ((uint32_t)(micros() - fromUs) < RACE_TIMEOUT_US)
    {
        if (!Serial1.available()) { continue; }
        uint32_t now = micros();
        char c = (char)Serial1.read();

        if (c == '\n' || c == '\r')
        {
            lineStart = true;
            pos = 0;
            continue;
        }
        if (lineStart && pos == 0) { firstUs = now; }
        lineStart = false;

        if (pos < sizeof(WAKE_LINE) - 1 && c == WAKE_LINE[pos])
        {
            pos++;
            if (pos == sizeof(WAKE_LINE) - 1) { return firstUs; }
        }
        else
        {
            pos = 0xFF;                          /* ikke denne linje; vent på næste linjeskift */
        }
    }
    return 0;
}

static void raceTrial(void)
{
    uint32_t delayUs = (uint32_t)random((long)RACE_DELAY_MAX_US);

    while (Serial1.available()) { (void)Serial1.read(); }
    delay(delayUs / 1000u);
    delayMicroseconds((unsigned int)(delayUs % 1000u));

    uint32_t endUs  = send(RC5_SYSTEM_HELIOS, RC5_CMD_MONITOR, true);
    uint32_t wakeUs = waitWakeLine(endUs);

    Serial.print(F("#Z "));
    Serial.print(delayUs);
    Serial.print(' ');
    if (wakeUs == 0) { Serial.println(F("TIMEOUT")); }
    else             { Serial.println((uint32_t)(wakeUs - endUs)); }
}

/* ===== Kommandoer ========================================================== */

static void help(void)
{
    Serial.println(F("helios_rig: 1=kmd12 3=kmd123 4=kmd124 m=kmd21 r=gentag(samme T) t=vend T x=fremmed system"));
    Serial.println(F("            F=front-LED B=bag-LED L=link aktiv l=link inaktiv p=link-puls 2 s"));
    Serial.println(F("            Z=race-forsoeg (kmd21, maaler til [STBY] vaagen paa RX1) ?=hjaelp"));
}

void setup()
{
    pinMode(PIN_LINK, OUTPUT);
    digitalWrite(PIN_LINK, LOW);                 /* inaktiv ved reset */
    carrierInit();
    carrierOff();
    Serial.begin(115200);
    Serial1.begin(DUT_BAUD);

    uint32_t seed = ((uint32_t)analogRead(A0) << 16) ^ micros();
    randomSeed(seed);

    Serial.print(F("#READY helios_rig seed="));
    Serial.println(seed);
    selectLed(false);
    help();
}

void loop()
{
    if (!Serial.available()) { return; }
    char c = (char)Serial.read();
    if (c < 0x21 || c > 0x7E) { return; }        /* CR/LF og støj ved port-åbning (HIL-010) */

    switch (c)
    {
        case '1': (void)send(RC5_SYSTEM_HELIOS, RC5_CMD_ON_OFF, true);    break;
        case '3': (void)send(RC5_SYSTEM_HELIOS, RC5_CMD_POWER_ON, true);  break;
        case '4': (void)send(RC5_SYSTEM_HELIOS, RC5_CMD_POWER_OFF, true); break;
        case 'm': (void)send(RC5_SYSTEM_HELIOS, RC5_CMD_MONITOR, true);   break;
        case 'r': (void)send(lastSystem, lastCommand, false);             break;
        case 't':
            toggleBit = !toggleBit;
            Serial.print(F("#T "));
            Serial.println(toggleBit ? 1 : 0);
            break;
        case 'x': (void)send(RC5_SYSTEM_FOREIGN, RC5_CMD_ON_OFF, true);   break;
        case 'F': selectLed(false); break;
        case 'B': selectLed(true);  break;
        case 'L': setLink(true);    break;
        case 'l': setLink(false);   break;
        case 'p': setLink(true); delay(LINK_PULSE_MS); setLink(false); break;
        case 'Z': raceTrial();      break;
        case '?': help();           break;
        default:
            Serial.print(F("#ERR "));
            Serial.println(c);
            break;
    }
}
