# RIDDIMIZER – uživatelská příručka

RIDDIMIZER je riddim basový syntezátor, který si zvuk bere z libovolného samplu.
Nahraješ zvuk, plugin z něj udělá oscilátor a protáhne ho riddim řetězcem
(tripletové chopy, comb, drive, flanger, chorus, OTT) s čistým mono subem pod tím.

## Rychlý start

1. Vlož RIDDIMIZER jako nástroj, drž nízkou notu (nejlíp D1–G1).
2. Přetáhni zvuk na waveform v bloku 01 (nebo na něj klikni a vyber soubor).
3. Mačkej **RIDDIMIZE**, dokud to nekousne. Šipky `<` `>` v hlavičce listují historií výsledků.
4. Dolaď makry dole.

Plugin funguje mono a s retriggerem: nová nota vždy restartuje rytmus i fázi oscilátorů,
takže každý úder je stejně tvrdý.

---

## Hlavička

| Prvek | Co dělá |
|---|---|
| `<` `>` | Předchozí / další výsledek RIDDIMIZE (posledních 64). |
| Jméno patche | Název samplu · číslo seedu. |
| **A / B** | Dvě paměti pro porovnání. Přepnutím se aktuální stav uloží do původního slotu. |
| **LEVEL MATCH** | Po každé změně zvuku (RIDDIMIZE, nový sample, A/B, historie i ruční otočení knobu; ne mute/solo a OUT) si plugin na pozadí potichu vyrenderuje jeden pattern, změří hlasitost (cíl cca −16 dB RMS) a nastaví korekci **ještě než zahraješ**. Ta pak drží pevně, takže se hlasitost během hraní nikdy nemění. Vedle je vidět korekce v dB. |
| **OUT** | Výstupní hlasitost. Na konci je měkký limiter, takže výstup nepřekročí 0 dBFS. |

## Co je nového ve verzi 1.1

- **ADSR a fade kroků** (blok 04), **Sample play** s laděním a regionem (blok 05), **TUNE MODE**
- šipky **< >** u názvu samplu: další / předchozí zvuk ve stejné složce
- **M / S** (mute / solo) pro sample a pro sub
- **MASTER DIST** na celý zvuk včetně subu
- filly a pattern se dají **přetáhnout jako WAV** do DAW
- **LEVEL MATCH** místo plovoucí automatické hlasitosti: stejná nota teď zní pokaždé stejně
- plugin sám hlídá **aktualizace**

## Aktualizace

Jednou denně se plugin podívá na GitHub. Když je venku novější verze, objeví se v hlavičce tlačítko
**UPDATE x.y.z**. Klikni na něj, plugin stáhne instalátor pro tvůj systém a otevře ho.
Po instalaci restartuj DAW.

## 01 · Source sample

- **M / S**: ztlumí sample, nebo ho nechá hrát samotný (solo).
- **< název >**: předchozí / další zvukový soubor ve stejné složce. Pod názvem je pozice ve složce (např. 2/12).
- **Waveform**: přetáhni sem audio (WAV, AIFF, FLAC, OGG, MP3; mono i stereo, max 30 s) nebo klikni a vyber soubor.
  Zelená čára je pozice skenu, zvýrazněné okno je velikost grainu a tenká bílá čára je živá pozice včetně modulace.
  Tyrkysové **značky START a END** na okrajích můžeš táhnout myší: určují region, ze kterého plugin hraje (mimo region je waveform ztmavený).
- **DNA** (počítá se automaticky):
  - **ROOT**: základní tón samplu (detekce YIN). Podle něj se sample ladí na hrané noty. Nemá-li sample výšku, ukáže se *Noise* a hraje se relativně k C3.
  - **NOISE**: kolik je v samplu šumu (0 % čistý tón, 100 % šum).
  - **BRIGHT**: spektrální těžiště, tedy jak je zvuk jasný.
  - **ATTACK**: Hard / Medium / Soft.

Krátké samply (do 10 s) se ukládají přímo do projektu, takže projekt funguje i na jiném počítači.

### Režimy zdroje

| Režim | Jak to zní | Co se děje |
|---|---|---|
| **PD CHAIN** (výchozí) | tlustý, zrnitý riddim (podle Serum presetu SQUARE 4) | Nehrající **sinus** fázově zkresluje (PD) nehrající **square** a ten fázově zkresluje **sample**. Slyšet je jen sample. V tomto režimu jsou knoby enginu **SINE PD** (sinus → square), **SQ PD** (square → sample) a **SQ RATIO** (o kolik je square výš, 2 = o oktávu). |
| **GRAIN** | organický, „mluvící“ | Sample se čte v grainech od pozice SCAN, přeladěných na hranou notu. |
| **RESYNTH x4** | klasický riddim bzučák | Ze samplu se vyřízne 64 jednotlivých period (napříč celým samplem), z nich se postaví pásmově omezená wavetable a hraje se ve více fázově posunutých kopiích (Square×4 princip). |
| **FM SOURCE** | agresivní, kovový | Square nosná vlna, kterou fázově moduluje sample. |

## 02 · Engine

| Knob | Význam |
|---|---|
| **SCAN** | Pozice v samplu (GRAIN, FM) nebo výběr periody (RESYNTH). |
| **COPIES** | Počet kopií oscilátoru (1–8). |
| **SPREAD** | Fázový posun mezi kopiemi. Tady vzniká Square×4 charakter. |
| **DETUNE** | Rozladění kopií (centy). |
| **GRAIN** | Délka grainu (GRAIN a FM SOURCE). |
| **FM** | Míra FM / fázové modulace. |
| **RATIO** | Poměr frekvence modulátoru. |
| **FOLD** | Wavefolder: ostřejší hrany, víc harmonických. |

Náhled nahoře ukazuje aktuální periodu ve všech kopiích.

## 03 · Sub

Čistý sinus až trojúhelník, vždy **mono** a **mimo efekty**. Hlavní bas má high-pass na frekvenci
**X-OVER** (Linkwitz-Riley 24 dB/okt), takže spodek patří jen subu.

| Prvek | Význam |
|---|---|
| **LEVEL** | Hlasitost subu (úplně vlevo = vypnuto). |
| **OCTAVE** | Pevný rejstřík subu: −1 = C1–B1 (33–62 Hz, výchozí), −2 = C0–B0, 0 = C2–B2. Sub bere ze zahrané noty jen tón, ne oktávu, takže hraní o oktávu výš nebo níž mění jen sample a spodek zůstává pevný. |
| **SHAPE** | Sinus → trojúhelník. |
| **X-OVER** | Dělicí frekvence mezi subem a hlavním basem. |
| **Sub follows bass envelope** | Zapnuto: sub se seká v rytmu s basem. Vypnuto: sub drží celou dobu noty. |

## 04 · Amp envelope

| Knob | Význam |
|---|---|
| **ATTACK / DECAY / SUSTAIN / RELEASE** | Obálka celé noty (bas i sub). Např. SUSTAIN 0 a DECAY 300 ms = bas během noty vyzní. |
| **FADE IN / FADE OUT** | Náběh a dozvuk každého kroku rytmu. Krátké hodnoty dají tvrdé sekání, delší měkčí wuby. |

Křivka vlevo ukazuje tvar obálky.

## 05 · Sample play

Platí jen pro zvuk ze samplu. Sub dál hraje podle zahrané noty.

| Prvek | Význam |
|---|---|
| **TUNE MODE** | **PITCH**: OCTAVE / SEMI / FINE přeladí sample. **FM**: sample zůstane ve své výšce a ladění místo toho určí poměr sinusového modulátoru, který ho frekvenčně moduluje (kovovější, „mluvící“ zvuk). **SWITCH**: střídá PITCH a FM v rytmu kroků (liché kroky FM). |
| **OCTAVE / SEMI / FINE** | ±3 oktávy, ±12 půltónů, ±100 centů. |
| **START / END** | Region v samplu (to samé jako značky ve waveformu). SCAN se pohybuje uvnitř regionu. |
| **PLAY** | Rychlost, kterou se pozice čtení posouvá regionem, dokud držíš notu. *Hold* = stojí na místě (klasický riddim). 1.00x = sample „hraje“ původní rychlostí, záporné hodnoty = pozpátku. Na konci regionu se vrací na začátek. |

## 06 · Rhythm

Step sekvencer synchronizovaný na tempo hostitele, který bas seká a zároveň moduluje zvolený parametr.

- **Rate**: délka kroku. **1/8T** je triplet osmin, tedy 12 kroků na takt (typický riddim).
- **Kroky**:
  - spodní řada teček: krok hraje nebo je ticho (klik přepíná, tažením přepínáš víc kroků naráz)
  - sloupce: hodnota modulace v kroku (táhni nahoru a dolů)
  - kroužek označuje krok, který právě hraje
- **Drives**: hlavní cíl modulace: *Scan position*, *Cutoff*, *FM amount*, *Fold* nebo *Volume only*.
- **Tvar kroku**: *DIP* (na začátku kroku vyskočí nahoru, lineárně klesá k polovině a kolem 64 % kroku spadne na nulu; převzato z LFO 1 Serum presetu), *SAW DOWN* (každý úder se otevře a zavře, klasický wub), *SQUARE*, *TRIANGLE*, *RAMP UP*.
- **STEPS**: délka patternu (1–16).
- **SWING**, **GATE**: posun sudých kroků a kolik z kroku zní.
- **DEPTH**: síla hlavní modulace.
- **+CUTOFF**, **+FM**: vedlejší modulace, které se hýbou spolu s hlavní (podbarví ji).
- **RETRIG**: zapnuto = pattern startuje s každou notou. Vypnuto = běží podle pozice v projektu.

## 07 · Fills

Drž tlačítko, nebo hraj MIDI noty **96–99** (v Abletonu C6–D#6, vysoko nad basovou linkou, aby se nepletly s basem):

| Nota | Fill | Co dělá |
|---|---|---|
| 96 | **GUNSHOT** | Rychlý pád výšky o 2 oktávy + FM výbuch (~180 ms). |
| 97 | **STOP** | Ztlumí bas i sub, dokud držíš. |
| 98 | **REVERSE** | Čte sample / periody pozpátku. |
| 99 | **BEND** | Ohne výšku o oktávu dolů během jedné doby. |

Fill noty nemění výšku basu, takže je můžeš hrát nad držícím tónem.

**WAV k přetažení:** každý fill má vpravo záložku **WAV**. Chyť ji a táhni do DAW: plugin fill vyrenderuje
(s aktuálním patchem, poslední zahranou notou a tempem projektu) a pustí ho jako audio soubor.
Kliknutí na záložku soubor jen vytvoří a ukáže ve Finderu / Průzkumníku.
**DRAG PATTERN LOOP AS WAV** udělá totéž s celým rytmickým patternem (jedna smyčka).
Soubory se ukládají do `Hudba/RIDDIMIZER/Renders` (macOS `~/Music/RIDDIMIZER/Renders`) a nikdy se nepřepisují.

## 08 · FX chain

Pořadí: **Filter → Drive (4× oversampling) → Post HP → Flanger → Chorus → OTT → Tame EQ → Soft clip**.
Každý modul má vypínač (zelená tečka).

| Modul | Parametry |
|---|---|
| **FILTER** | LOWPASS, BANDPASS, NOTCH, COMB. *KEYTRACK* ladí comb na hranou notu (CUTOFF pak určuje násobek). *AFTER DRIVE* přesune filtr za zkreslení. |
| **DRIVE** | TUBE / DIODE / FOLD, síla v dB a high-pass po zkreslení (čistí bahno pod basem). |
| **FLANGE** | TIME (ms), FB (záporný = kovovější), MIX. *TUNE TO NOTE* nastaví zpoždění na periodu hrané noty, takže kovová rezonance hraje v tónině. |
| **CHORUS** | 3 hlasy, DEPTH, MIX. |
| **OTT** | 3 pásma (88 Hz / 2,5 kHz), současně upward i downward komprese podle Ableton OTT presetu. DEPTH, TIME. |
| **CLIP + TAME** | CEIL = strop soft clipu, TAME / CUT = zářez proti ostrým výškám (typicky 2–3 kHz). |
| **MASTER DIST** | Zkreslení na **celý zvuk včetně subu**, až za vším ostatním. SOFT (sytý tanh), HARD (tvrdý clip), CRUSH (bitcrusher + snížení vzorkovací frekvence). DRIVE, TONE (low-pass, *OPEN* = vypnutý), MIX. Ve výchozím stavu vypnuté. |

## Makra

| Makro | Ovládá |
|---|---|
| **GRIT** | drive (±12 dB) + FM |
| **WUB** | hloubku rytmické modulace |
| **METAL** | feedback a mix flangeru + rezonanci combu |
| **SQUASH** | hloubku OTT |
| **FLOW** | swing + délku gate |

Makra jsou relativní: 50 % = beze změny, takže fungují nad každým patchem.

## RIDDIMIZE

Vygeneruje nový patch ze stejného samplu:

1. Podle DNA zvolí engine: tonální zvuk → RESYNTH, šum → GRAIN, krátký perkusivní → FM SOURCE (občas schválně jinak).
2. SCAN nastaví na zajímavá místa v samplu (místa s největší změnou spektra).
3. Vybere rytmus z knihovny riddim patternů a nechá prostor před snarem na dobách 2 a 4.
4. Efekty přizpůsobí zvuku: tmavý sample dostane víc driveu, jasný spíš comb a flanger. Flanger často naladí na notu.
5. Sub nechá čistý a mono a makra vrátí na 50 %.

Každý výsledek má **seed**, stejný seed se stejným samplem dá stejný patch.
**LOCK** v rohu bloku (Engine, Sub, Rhythm, FX) ten blok při RIDDIMIZE nemění.

## Tipy

- Riddim žije v rozsahu D1–G1 (cca 37–49 Hz pro sub, hlavní bas od X-OVER nahoru).
- Pro klasický Square×4 zvuk: RESYNTH, COPIES 4, SPREAD 15–30°, filtr COMB s KEYTRACK, flanger se záporným FB.
- Vokály a mluvené slovo v režimu GRAIN dávají „talking“ basy.
- Když je to moc ostré, stáhni TAME CUT a OTT DEPTH, ne celý drive.
