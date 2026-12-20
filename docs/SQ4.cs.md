# RIDDIMIZER SQ4

Druhý plugin v balíku. Kopíruje Serum 2 preset **SQUARE 4 (12)**: místo wavetable *Prime* v Osc A hraje **tvůj sample**.
Nic navíc, jen řetězec presetu.

![RIDDIMIZER SQ4](sq4-screenshot.png)

## Jak se používá

1. Vlož **RIDDIMIZER SQ4** jako nástroj.
2. Přetáhni zvuk do pole **INPUT** (nebo na něj klikni). Šipky **< >** přepínají samply ve stejné složce.
3. V poli **RESULT** hned uvidíš, co se se samplem stalo: plugin potichu vyrenderuje notu **C2** a ukáže průběh vlny a spektrum. Překreslí se po každé změně knobu.
4. **▶ PREVIEW C2** výsledek přehraje bez MIDI (drž tlačítko).
5. **DRAG WAV TO DAW**: chyť a přetáhni výsledek do DAW jako audio (32bit float, jako export ze Serumu). Kliknutí soubor jen ukáže ve Finderu.
6. Hraje se normálně z MIDI, polyfonně (8 hlasů), jako v Serumu.

| Knob | Co dělá |
|---|---|
| **PHASE DIST** | Síla phase distortion Osc A ze sinusu Osc B (v presetu 60 %). |
| **DISTORTION** | Všechno zkreslení v presetu naráz (drive filtru 2, 4stupňová distorze v FX busu, tape saturace): 0 % čisté, 100 % jako preset, 200 % dvojnásob. |
| **CLEAN** | Krotí hlučné samply: ořízne nejvyšší harmonické a zprůměruje sousední periody. *AUTO* (50 %) to řídí podle naměřené šumovosti samplu, 0 % = vypnuto, 100 % = maximum. |
| **OUTPUT** | Hlasitost. Výstup není limitovaný, stejně jako v Serumu (může jít přes 0 dBFS). |

## Co je uvnitř (podle presetu a screenshotů)

- **LFO 1** (1/2 noty, retrig, vlastní křivka: vyskočí nahoru, lineárně klesá k polovině, kolem 64 % spadne na nulu) řídí: hlasitost A (100 %) a B (66 %), WT pozici A (52 %), unison detune A (55 %), Filter 1 freq (±74 %), Filter 2 freq (−32 %) a drive (44 %), EQ v FX busu (FreqL −15 %, FreqH +16 %, VolH +11 %), drive distorze (45 %).
- **LFO 2** (envelope) lehce ladí celý nástroj (Main Tuning 10 %).
- **Osc A** = tvůj sample jako wavetable (64 period napříč samplem), oktáva −2, unison 7, fáze 180°, **warp PD (B)**.
- **Osc B** = sinus, oktáva −1, zdroj PD a zároveň slyšet přes filtr.
- **Filter 1** BP12 → **Filter 2** Phase48N (keytrack).
- **Main FX:** Dimension (size 7 %, mix 39 %) → multiband kompresor (−12,2 dB, 3:1, +18,2 dB) → EQ (+18,2 dB na 194 Hz) → mono bas pod 118 Hz.
- **FX Bus 1** (50 %): 4stupňová distorze → EQ (−16,6 dB kolem 611 Hz, posouvá LFO) → kompresor → HP24.
- Delay v presetu je vypnutý, Hyper má mix 0, phaser má nulovou hloubku a Osc C i sub jsou potichu, takže je plugin nepoužívá.

## Co je odhad

Serum neukládá všechno a vnitřní algoritmy Xferu nejsou veřejné. Tohle je dopočítané a doladěné podle tvého renderu C2:

- přesný algoritmus PD z oscilátoru (tady fázová modulace),
- strmost a rezonance filtrů BP12 a Phase48N,
- detektor a časování kompresorů,
- routing do FX busů (bus 2 s tape saturací render nepotvrdil, takže je vypnutý),
- EQ, který LFO moduluje (bráno, že je v FX busu 1).

Proti referenci (Serum s *Prime*) sedí rozložení energie od 300 Hz do 20 kHz zhruba do pár dB a sedí i délka a dozvuk noty.
Pro přesné doladění je potřeba stejný sample v RIDDIMIZER SQ4 a v Serumu (Osc A) a jeho render C2.
