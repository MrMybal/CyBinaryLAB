# Fuzzing du moteur CyBinaryLab

Ce dossier contient des cibles de fuzzing pour les analyseurs du moteur, qui lisent des
fichiers hostiles. Chaque harnais lit l'entrée du fuzzer à travers une `MemorySource` et
utilise des limites réduites (`ParseLimits`, `ScanOptions`, `SampleLimits`, `FragmentOptions`)
pour que chaque entrée s'exécute en quelques millisecondes.

**Contrat** : un rejet attendu est une exception `cybinarylab::Error`, et c'est la seule que les
harnais interceptent. Tout le reste est une découverte : plantage, autre type d'exception,
rapport AddressSanitizer, dépassement du délai (`-timeout`) ou invariant violé (message
`==CyBinaryLab fuzz== invariant violated: ...` suivi de `abort()`).

## Cibles

| Cible | API exercées | Invariants vérifiés |
|---|---|---|
| `cybinarylab_fuzz_zip` | `inspect_zip` (au début et après un préfixe), `inspect_zip_at_end_record` (8 derniers EOCD), `verify_zip_entry`, `read_zip_entry` | étendues dans la source, taille lue = taille déclarée |
| `cybinarylab_fuzz_images` | `inspect_png`, `inspect_bmp`, `inspect_wave` (source entière, `SliceSource`, décalage 1) | blocs et pixels dans leur fichier |
| `cybinarylab_fuzz_scan` | `SignatureScanner::scan` et `identify` (règle personnalisée à décalage relatif), `annotate_detection`, `extension_matches` | enfants d'annotation contenus dans leur parent |
| `cybinarylab_fuzz_samples` | `decode_samples`, `bit_statistics`, `rs_statistics`, `bit_plane`, `extract_bits` | comptage des positions, canaux ou bits hors limites rejetés |
| `cybinarylab_fuzz_hex` | `parse_hex_pattern`, `find_hex` | résultats identiques à une recherche naïve |
| `cybinarylab_fuzz_text` | `inspect_text` (ASCII, UTF-8, UTF-16 LE/BE) | sortie UTF-8 valide, séquences invalides ordonnées |
| `cybinarylab_fuzz_diff` | `diff_bytes` (modes `aligned` et `resynchronize`) | hunks ordonnés, intervalles égaux entre les hunks |
| `cybinarylab_fuzz_fragments` | `find_fragment_headers`, `recover_fragmented_blocks` | étendues récupérées contiguës et dans la source |
| `cybinarylab_fuzz_volumes` | `inspect_partitions` (MBR, GPT), `inspect_fat` (FAT12/16/32, entrées supprimées) | partitions et étendues dans la source, étendues pas plus longues que le fichier |
| `cybinarylab_fuzz_rules` | `RuleSet` (texte de règles jusqu'au premier NUL, puis données), règles fixes, `digests` | correspondances dans la plage analysée, longueurs des empreintes |
| `cybinarylab_fuzz_executable` | `inspect_executable`, `file_offset_to_va`, `va_to_file_offset` (uniquement si `CYBINARYLAB_WITH_LIEF=ON`) | images et sections dans la source |

Format des entrées des harnais à paramètres :

- `hex` : motif textuel jusqu'au premier `\n` (512 octets au plus), puis le texte où chercher.
  Un second passage construit un motif binaire : octet 0 = longueur - 1 (modulo 16), puis des
  paires (valeur, masque).
- `diff` : octet 0 = point de coupure, octet 1 = lookahead, octet 2 = taille d'ancre et limite
  de hunks, puis les deux entrées gauche et droite concaténées.
- `fragments`, `samples`, `scan` : le **dernier** octet sert de sélecteur (géométrie des blocs,
  `allow_structure_only`, profil d'extraction, `include_unverified`), pour que les seeds gardent
  leur signature au début.

## Options CMake

Le `CMakeLists.txt` racine ajoute ce dossier quand `CYBINARYLAB_BUILD_FUZZERS=ON`.

| Option | Défaut | Rôle |
|---|---|---|
| `CYBINARYLAB_BUILD_FUZZERS` | `OFF` | Construit les cibles de ce dossier |
| `CYBINARYLAB_FUZZ_ENGINE` | `replay` | `libfuzzer` : vrai fuzzing (libFuzzer + ASan). `replay` : exécutables ordinaires avec leur propre `main` qui rejouent des fichiers ou dossiers |
| `CYBINARYLAB_FUZZ_SANITIZE_REPLAY` | `OFF` | Mode `replay` compilé avec AddressSanitizer (et UBSan hors MSVC) |
| `CYBINARYLAB_FUZZ_INSTRUMENT_LIBRARY` | `ON` | Applique aussi l'instrumentation (couverture + ASan) à la cible `CyBinaryLab` |
| `CYBINARYLAB_FUZZ_SECONDS` | `60` | Durée des cibles `cybinarylab_fuzz_<nom>_run` |

En mode `libfuzzer`, la bibliothèque `CyBinaryLab` elle-même est instrumentée : utilisez un
répertoire de build dédié (par exemple `build/fuzz-libfuzzer`), une bibliothèque statique
(`BUILD_SHARED_LIBS=OFF`) et la configuration `RelWithDebInfo` ou `Release`. L'ASan de MSVC est
incompatible avec `/RTC1`, donc avec la configuration `Debug`.

## Corpus de départ

Chaque cible rejoue et fuzze à partir de trois dossiers :

1. `tests/fixtures/executable` (PE, ELF, Mach-O) ;
2. `tests/corpus` (textes, PDF, `documents.zip`) ;
3. `<build>/tests/fuzz/seeds/generated`, produit à la compilation par
   `cybinarylab_fuzz_seed_generator` (`seed_generator.cpp`). Le corpus du dépôt ne contient ni
   PNG, ni BMP, ni WAV, ni ZIP64 : le générateur écrit 38 entrées valides (PNG avec CRC et zlib
   corrects pour chaque type de couleur, BMP 24/32 bits, WAV PCM et flottant, ZIP stocké,
   DEFLATE, descripteur de données, ZIP64 avec bloc extra et localisateur, ZIP embarqué,
   fichier composite pour le scan, artefacts fragmentés, motifs hexadécimaux, textes UTF-8/16,
   paires pour le diff).

`cybinarylab.dict` est un dictionnaire libFuzzer commun (signatures, noms de blocs, champs
ZIP64, valeurs maximales).

## Construire et tester en mode replay (tout compilateur)

Depuis une invite « x64 Native Tools Command Prompt for VS 2022 » (ou après
`call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"`) :

```bat
cmake -S . -B build\fuzz-replay -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo ^
      -DBUILD_SHARED_LIBS=OFF -DCYBINARYLAB_BUILD_FUZZERS=ON -DCYBINARYLAB_FUZZ_ENGINE=replay
cmake --build build\fuzz-replay
ctest --test-dir build\fuzz-replay -L fuzz --output-on-failure
```

Un test ctest `cybinarylab_fuzz_<nom>_replay` est enregistré par cible ; il rejoue l'entrée
vide puis tous les fichiers des trois dossiers de seeds. Si `CYBINARYLAB_BUILD_TESTS=OFF`, la
racine n'appelle pas `enable_testing()` : lancez alors
`ctest --test-dir build\fuzz-replay\tests\fuzz`.

Rejouer un fichier ou un dossier à la main :

```bat
build\fuzz-replay\tests\fuzz\cybinarylab_fuzz_zip.exe chemin\vers\crash-1234 autre\dossier
```

## Fuzzer avec libFuzzer (MSVC 2022)

```bat
cmake -S . -B build\fuzz-libfuzzer -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo ^
      -DBUILD_SHARED_LIBS=OFF -DCYBINARYLAB_BUILD_FUZZERS=ON -DCYBINARYLAB_FUZZ_ENGINE=libfuzzer
cmake --build build\fuzz-libfuzzer
ctest --test-dir build\fuzz-libfuzzer -L fuzz --output-on-failure
```

Les harnais sont compilés avec `/fsanitize=address /fsanitize=fuzzer`, la bibliothèque avec
`/fsanitize=address /fsanitize-coverage=...`. `clang_rt.asan_dynamic-x86_64.dll` (et
`LIEF.dll` si besoin) sont copiés à côté des exécutables, qui se lancent donc aussi hors
de l'invite développeur.

Lancer une cible pendant `CYBINARYLAB_FUZZ_SECONDS` secondes :

```bat
cmake --build build\fuzz-libfuzzer --target cybinarylab_fuzz_zip_run
```

Le corpus grandit dans `build\fuzz-libfuzzer\tests\fuzz\work\zip\corpus` et les plantages
sont écrits dans `...\work\zip\artifacts\crash-<sha1>` (ou `timeout-*`, `oom-*`). Équivalent
manuel, avec d'autres options libFuzzer :

```bat
cd build\fuzz-libfuzzer\tests\fuzz
cybinarylab_fuzz_zip.exe -max_total_time=600 -timeout=10 -rss_limit_mb=2048 ^
    -dict=..\..\..\..\tests\fuzz\cybinarylab.dict -artifact_prefix=work\zip\artifacts\ ^
    work\zip\corpus ..\..\..\..\tests\fixtures\executable ..\..\..\..\tests\corpus seeds\generated
```

Seul le premier dossier reçoit les nouvelles entrées ; les suivants sont lus seulement.

Reproduire puis réduire un plantage :

```bat
cybinarylab_fuzz_zip.exe work\zip\artifacts\crash-1234
cybinarylab_fuzz_zip.exe -minimize_crash=1 -runs=10000 work\zip\artifacts\crash-1234
```

Fusionner un corpus pour le garder petit :

```bat
cybinarylab_fuzz_zip.exe -merge=1 work\zip\corpus-min work\zip\corpus
```

### LIEF

`cybinarylab_fuzz_executable` n'est construit qu'avec `-DCYBINARYLAB_WITH_LIEF=ON
-DLIEF_DIR=...`. Les deux variantes du SDK fonctionnent :

- LIEF partagé : `-DLIEF_SHARED_LIBS=ON` (runtime `/MD` par défaut) ;
- LIEF statique : `-DLIEF_SHARED_LIBS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`. LIEF
  n'étant pas compilé avec ASan, les annotations de conteneurs de la STL
  (`_DISABLE_STRING_ANNOTATION`, `_DISABLE_VECTOR_ANNOTATION`) sont alors désactivées
  automatiquement pour éviter l'erreur LNK2038 `annotate_string`/`annotate_vector`.

LIEF est une dépendance précompilée sans instrumentation de couverture : le fuzzer ne voit que
les branches du code de normalisation de CyBinaryLab, mais un plantage dans LIEF reste une
découverte (à signaler en amont).

## Clang et Linux

Avec Clang (`clang++` ou `clang-cl`), le mode `libfuzzer` utilise
`-fsanitize=address,fuzzer` pour les harnais et `-fsanitize=address,fuzzer-no-link` pour la
bibliothèque. GCC ne fournit pas libFuzzer : utilisez le mode `replay`, éventuellement avec
`-DCYBINARYLAB_FUZZ_SANITIZE_REPLAY=ON` (ASan + UBSan).

```sh
CC=clang CXX=clang++ cmake -S . -B build/fuzz-clang -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCYBINARYLAB_BUILD_FUZZERS=ON -DCYBINARYLAB_FUZZ_ENGINE=libfuzzer
cmake --build build/fuzz-clang --target cybinarylab_fuzz_scan_run
```

## Ajouter une cible

1. Créer `fuzz_<nom>.cpp` qui définit `extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t*, std::size_t)`,
   encapsule chaque appel au moteur dans `fuzz::guard(...)` et utilise `fuzz::parse_limits()`.
2. Ajouter `<nom>` à `cybinarylab_fuzz_targets` dans `CMakeLists.txt`.
3. Si le format n'a pas de seed dans le dépôt, l'ajouter à `seed_generator.cpp`.

## Fichiers

- `CMakeLists.txt` : options, drapeaux, cibles, tests ctest et cibles `_run` ;
- `fuzz_common.hpp` : limites, `guard`, `expect` ;
- `fuzz_*.cpp` : un harnais par famille d'API ;
- `replay_main.cpp` : `main` du mode replay ;
- `replay_libfuzzer.cmake` : pilote ctest du mode libFuzzer (passe chaque seed comme fichier,
  pour ne jamais écrire dans les dossiers de seeds) ;
- `seed_generator.cpp` : générateur des seeds synthétiques ;
- `cybinarylab.dict` : dictionnaire libFuzzer.
