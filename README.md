# Otkrivanje-010

**Otkrivanje** je program i VST3 plugin za Windows 11 koji iz audio datoteka prepoznaje **tonalitet (key)** i **tempo (BPM)**.
Radi kao samostalni program i kao plugin u Ableton Liveu i drugim DAW programima koji podržavaju VST3.

## Mogućnosti

**Tonalitet**
- Rezultat u četiri notacije: klasična (`A mol`), kratka (`Am`), Camelot (`8A`) i Open Key (`1m`).
- Pouzdanost rezultata i alternativni tonaliteti s postotkom.
- Procjena štimunga, npr. `A = 438,2 Hz (-7 c)`. Snimke koje nisu na 440 Hz automatski se ispravljaju prije analize.
- Prepoznavanje modulacija (promjena tonaliteta unutar pjesme), s vremenom promjene i prikazom na valnom obliku.
- Kromagram s istaknutim tonovima prepoznate ljestvice.

**Tempo**
- Decimalni BPM, npr. `127.98`, s preciznim beat gridom za stalan tempo.
- Prepoznavanje promjenjivog tempa (živa svirka), s rasponom i krivuljom tempa.
- Gumbi `/2` i `x2` za odabir metričke razine kad je tempo upola ili dvostruko od očekivanog.
- Odabir raspona BPM-a, npr. `70 - 140`, u koji se rezultat automatski smješta.
- U pluginu se prikazuje i tempo Ableton projekta te razlika u odnosu na pjesmu.

**Rad s datotekama**
- Formati: WAV, AIFF, FLAC, MP3, OGG, WMA i M4A/AAC.
- Datoteke ili cijele mape (s podmapama) dodaju se povlačenjem u prozor ili tipkama.
- Analiza u pozadini, bez blokiranja DAW-a.
- Izvoz rezultata u CSV (Excel, s hrvatskim postavkama: `;` i decimalni zarez).
- Rezultati se spremaju u Ableton projekt, pa nakon ponovnog otvaranja nije potrebna nova analiza.
- Desni klik na datoteku: kopiraj rezultat, ponovno analiziraj, prikaži u mapi, ukloni.

## Preuzimanje i instalacija (Windows 11)

1. Na GitHubu otvori **Actions**, pa zadnji uspješni **Build**. Na dnu stranice, pod **Artifacts**, preuzmi:
   - **Otkrivanje-Setup**: instalacijski program (preporučeno), ili
   - **Otkrivanje-Windows-x64**: plugin i program bez instalacije.
2. **Instalacijski program** postavlja:
   - VST3 plugin u `C:\Program Files\Common Files\VST3\Otkrivanje.vst3`
   - samostalni program u `C:\Program Files\Otkrivanje\Otkrivanje.exe` (s prečacem u Start izborniku)
3. **Ručna instalacija:** kopiraj mapu `Otkrivanje.vst3` u `C:\Program Files\Common Files\VST3\`.

Program nije digitalno potpisan, pa Windows SmartScreen može prikazati upozorenje
"Windows je zaštitio vaše računalo". Klikni **Više informacija**, pa **Svejedno pokreni**.

Nije potrebno instalirati Visual C++ Redistributable (runtime je ugrađen).

### Ableton Live

1. Otvori *Options → Preferences → Plug-Ins*, uključi **Use VST3 Plug-In System Folders** i klikni **Rescan**.
2. Plugin se nalazi u pregledniku pod *Plug-Ins → VST3 → Voyager Square → Otkrivanje*.
3. Povuci ga na bilo koju audio stazu. Plugin ne mijenja zvuk, signal samo prolazi.
4. Otvori prozor plugina i povuci audio datoteke ili mape iz Windows Explorera, ili klikni **+ Datoteke** / **+ Mapa**.

Plugin radi i u drugim VST3 programima (FL Studio, Cubase, Reaper, Studio One, Bitwig...).

## Upotreba

| Element | Opis |
|---|---|
| **Popis (lijevo)** | Sve dodane datoteke s tonalitetom, Camelot oznakom i BPM-om. Klik na zaglavlje stupca sortira (npr. po Camelotu za harmonijsko miksanje). |
| **Tonalitet** | Glavni rezultat, pouzdanost, alternative, štimung i modulacije. |
| **Tempo** | BPM, stalan/promjenjiv tempo, pouzdanost, tempo projekta i gumbi za metričku razinu. |
| **Valni oblik** | Beat grid (narančaste linije), segmenti tonaliteta kod modulacije i krivulja tempa kod promjenjivog tempa. |
| **Raspon BPM** | Ako se glazba sustavno prepoznaje upola ili dvostruko brže (npr. drum & bass kao 87 umjesto 174), odaberi raspon, npr. `100 - 200`. |
| **Notacija** | Klasična, kratka, Camelot ili Open Key. |
| **Enter** | Kopira rezultat odabrane datoteke, npr. `A mol (Am, 8A) - 127.98 BPM`. |
| **Delete** | Uklanja odabranu datoteku s popisa. |

Analizira se do prvih 15 minuta svake datoteke. To je dovoljno za pjesme, a kod dugih DJ miksova prikazuje se napomena.

## Kako radi

**Tempo:**
1. **Onset envelope:** SuperFlux spektralni tok, zasebno za niske, srednje i visoke frekvencije.
2. **Periodičnost:** generalizirana autokorelacija u kliznim prozorima, s pojačanjem harmonika.
3. **Metrička razina:** apriorna razdioba tempa i kazna za izmjenu jakih i slabih udaraca (znak da je tempo prebrz).
4. **Udarci:** praćenje dinamičkim programiranjem (Ellis), pa precizno podešavanje perioda i faze rešetke za decimalni BPM.

**Tonalitet:**
1. **Razdvajanje:** harmonijsko-perkusivno razdvajanje, kako bubnjevi ne bi kvarili rezultat.
2. **Štimung i kromagram:** procjena štimunga i HPCP kromagram iz spektralnih vrhova, uz zaseban bas-kromagram.
3. **Profili:** usporedba s profilima tonaliteta (Krumhansl-Kessler, Temperley, Sha'ath) proširenima alikvotima. Time se smanjuje zamjena dura i mola.
4. **Modulacije:** ocjene u kliznim prozorima povezane Viterbijevim algoritmom.

## Točnost

Na **sintetičkom** testnom skupu (120 nasumičnih zapisa: pop, EDM, balada, swing; dur/mol; različit štimung i tempo):

| Mjera | Rezultat |
|---|---|
| Tonalitet točno | 87,5 % |
| Tonalitet MIREX ocjena | 91,8 % |
| Tempo (±4 %) | 93,3 % |
| Tempo uz toleranciju na oktavu (×2, ÷2) | 100 % |
| Preciznost ±0,1 BPM (stalan tempo) | 100 % |
| Brzina | oko 45× brže od realnog vremena (pjesma od 3 min za ~4 s, po jezgri) |

Preostale greške kod tonaliteta su gotovo uvijek zamjena s paralelnim tonalitetom (npr. A mol ↔ C dur)
ili kvintom, što je inače najčešća greška svih programa za detekciju tonaliteta.

Sintetički zapisi nisu isto što i prava glazba. Za mjerenje na vlastitoj glazbi koristi `otkrivanje-cli`
s datotekom točnih vrijednosti (vidi niže).

## Naredbeni redak: `otkrivanje-cli`

```
otkrivanje-cli [opcije] <datoteke ili mape>...
  --csv <datoteka.csv>   spremi rezultate u CSV
  --range <min>-<max>    raspon BPM-a, npr. 70-140
  --eval <tocno.csv>     usporedi s točnim vrijednostima
  --threads <n>          broj paralelnih analiza
```

Primjer mjerenja točnosti na vlastitoj glazbi:

```
otkrivanje-cli "D:\Glazba\Test" --eval tocno.csv
```

`tocno.csv` sadrži naziv datoteke, tonalitet i BPM (odvojeno s `;`, `,` ili tabulatorom). Tonalitet može biti u bilo kojoj
notaciji: `Am`, `A minor`, `8A`, `1m`, `F# major`...

```
pjesma1.mp3;Am;128
pjesma2.wav;F#m;174
pjesma3.flac;Eb;96
```

## Prevođenje iz izvornog koda

Potrebno: CMake 3.22+, Visual Studio 2022 (C++) i Git. JUCE 8 preuzima se automatski.

```
cmake -S . -B build -A x64
cmake --build build --config Release --target Otkrivanje_VST3 Otkrivanje_Standalone OtkrivanjeCli
```

Rezultat:
- `build\plugin\Otkrivanje_artefacts\Release\VST3\Otkrivanje.vst3`
- `build\plugin\Otkrivanje_artefacts\Release\Standalone\Otkrivanje.exe`

Testovi jezgre (bez JUCE-a, rade i na Linuxu i macOS-u):

```
cmake -S . -B build-core -DOTK_BUILD_PLUGIN=OFF
cmake --build build-core
ctest --test-dir build-core --output-on-failure
build-core/tests/otk_bench 100
```

## Struktura projekta

```
core/       jezgra za analizu (C++17, bez vanjskih ovisnosti)
  src/TempoDetector.cpp   tempo i beat grid
  src/KeyDetector.cpp     tonalitet, štimung, modulacije
plugin/     JUCE plugin i samostalni program (sučelje, učitavanje datoteka, red analize)
cli/        alat za naredbeni redak
tests/      testovi i sintetički generator glazbe s poznatim tonalitetom i tempom
installer/  Inno Setup skripta za Windows instalacijski program
```

## Licenca

Projekt koristi [JUCE 8](https://juce.com), koji je dostupan pod licencom AGPLv3 ili pod komercijalnom JUCE licencom
(postoji besplatna razina za male prihode). Prije komercijalne distribucije zatvorenog koda provjeri uvjete JUCE licence.
