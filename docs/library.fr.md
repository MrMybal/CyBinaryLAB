# Référence de la bibliothèque CyBinaryLab

Bibliothèque C++20 sous licence MIT pour l’analyse forensique de fichiers et de flux binaires. La cible CMake `CyBinaryLab::CyBinaryLab` peut être liée à une application, à un traitement par lots ou à un outil en ligne de commande. L’API expose des résultats structurés et des offsets sur 64 bits.

## Compiler et intégrer

Avec CMake 3.21 ou plus récent et une chaîne C++20. Sous Windows avec Ninja, exécuter ces commandes depuis une invite développeur x64 de Visual Studio.

Pour une installation MSVC localisée, utiliser une invite UTF‑8 (`chcp 65001`) avant de configurer Ninja afin que le suivi des dépendances d’en-têtes utilise le même encodage que le compilateur.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build --prefix out/cybinarylab
```

La compilation de base fonctionne hors ligne. Activer `BUILD_SHARED_LIBS` pour produire une bibliothèque dynamique. Les tests sont activés lorsque CyBinaryLab est le projet principal et peuvent être pilotés par `CYBINARYLAB_BUILD_TESTS`.

```cmake
find_package(CyBinaryLab 0.5 CONFIG REQUIRED)
target_link_libraries(mon_application PRIVATE CyBinaryLab::CyBinaryLab)
```

Passer le préfixe d’installation dans `CMAKE_PREFIX_PATH`. Pour une intégration par les sources, utiliser `add_subdirectory(CyBinaryLab)` avec la même cible.

Les applications qui utilisent CyUI peuvent ajouter le [module d’interface CyBinaryLab::UI](../ui/README.md) à leur propre fenêtre ou panneau.

La [version autonome](../app/README.md) regroupe le moteur et ces panneaux dans une application native. Le chat interroge les fichiers ouverts via CyToolsCore. `cybinarylab-mcp` expose le même catalogue d’analyse aux clients IA externes via le protocole MCP stdio de CyToolsCore.

Recompiler les applications qui utilisaient CyBinaryLab 0.4 avec les en-têtes 0.5. Les structures d’analyse d’exécutables exposent désormais le caractère exécutable des sections et l’ordre des octets des instructions.

## API forensique

| Besoin | API et formats |
|---|---|
| Accès aux preuves | `FileSource`, `MemorySource`, `SliceSource` ou une implémentation de `ByteSource`. Lecture de plages, copie vers un flux et SHA-256. |
| Identification | `SignatureScanner::identify` et `extension_matches` pour le triage natif. `PronomCatalog` expose les PUID, versions et extensions du catalogue complet, et interroge DROID pour les signatures binaires et de conteneurs. |
| Carving contigu | `SignatureScanner::scan` valide les structures PNG, BMP non compressé 24/32 bits, RIFF/WAVE, ZIP et ZIP64. Les offsets et longueurs validés sont directement utilisables par `copy_bytes` et `sha256`. |
| Carving fragmenté | `find_fragment_headers` relève les débuts alignés sur des blocs. `recover_fragmented_blocks` et `recover_fragments` cherchent des reconstructions parmi les blocs ou plages candidates. `validate_fragments` vérifie un assemblage fourni par l’analyste. |
| Archives et documents Office | `inspect_zip` inventorie les entrées ZIP et ZIP64 et indique une disposition OOXML plausible. `read_zip_entry`, `copy_zip_entry` et `verify_zip_entry` valident le CRC des membres stockés ou DEFLATE. La copie en flux est utilisable pour les gros membres ZIP64. |
| Entropie et texte | `entropy` calcule l’entropie de Shannon sur fenêtres, éventuellement chevauchantes. `find_ascii_strings` produit des plages exactes et des aperçus bornés. |
| Hexadécimal | `find_hex`, `inspect_integer`, `inspect_float`, `inspect_text`, `diff_bytes` et `annotate_detection` s’appliquent à toute source `ByteSource`. |
| Exécutables, en option | `inspect_executable` inventorie les sections, imports et symboles PE, ELF et Mach‑O. `file_offset_to_va` et `va_to_file_offset` traduisent leurs coordonnées. Activer `CYBINARYLAB_WITH_LIEF` avec un SDK LIEF 1.x. |
| Désassemblage, en option | `disassemble_section` lit les sections exécutables sur `ByteSource` et retourne les instructions avec leurs octets, offsets, adresses virtuelles et opérandes. Activer `CYBINARYLAB_WITH_CAPSTONE` avec Capstone 5.0.7 ou plus récent dans la série 5.x. |
| Stéganalyse spatiale et audio | `decode_samples` lit les PNG directs non entrelacés 8 bits, les BMP non compressés 24/32 bits et les WAV PCM 8/16 bits. `bit_plane`, `bit_statistics`, `rs_statistics` et `extract_bits` donnent accès aux plans de bits, au χ² sur paires, aux compteurs RS et aux flux reconstruits par profil. |
| PDF, en option | `inspect_pdf` inventorie les pièces jointes déclarées dans l’arbre `EmbeddedFiles`. `read_pdf_attachment` lit une pièce jointe par sa clé, avec plafond de taille. Activer `CYBINARYLAB_WITH_QPDF` avec qpdf 12. |
| Empreintes | `digests` calcule MD5, SHA-1 et SHA-256 en une seule passe, pour comparer une preuve aux bases de fichiers connus (NSRL, listes de hachages). |
| Volumes | `inspect_partitions` lit une table MBR (partitions étendues comprises) ou GPT dont les CRC sont vérifiés. `inspect_fat` parcourt un système FAT12, FAT16 ou FAT32 avec les noms longs, les chaînes de clusters et les entrées supprimées ; chaque fichier reçoit ses étendues dans la source, prêtes pour `copy_bytes`. NTFS, exFAT et ext4 ne sont pas lus. |
| Règles YARA | `RuleSet` compile un sous-ensemble du langage YARA sans dépendance : chaînes texte (`nocase`, `wide`, `ascii`, `fullword`) et hexadécimales (jokers, sauts bornés), comptes, `at`, `in`, `of`, `filesize`, `uintN`, règles `private` et `global`. Toute autre construction (expressions régulières, modules, `for`…) est refusée avec le numéro de ligne. |
| Indicateurs d’exécutable | `assess_executable` signale les sections inscriptibles et exécutables, le code compressé ou chiffré, les noms de packers, un point d’entrée hors du code, peu d’imports et les imports regroupés par capacité (injection, anti-débogage, réseau…). Ce sont des pistes, pas un verdict. |
| JPEG, en option | `read_jpeg_coefficients` restitue les blocs DCT quantifiés et les tables de quantification. `jpeg_coefficient_statistics` compte la parité et le signe par position dans chaque bloc. Activer `CYBINARYLAB_WITH_JPEG` avec une libjpeg fournissant `jpeg_mem_src`, par exemple libjpeg-turbo. |

```cpp
#include <cybinarylab/cybinarylab.hpp>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) return 1;

    const cybinarylab::FileSource source(argv[1]);
    const cybinarylab::SignatureScanner scanner;
    const auto result = scanner.scan(source, source.extent());

    for (const auto& hit : result.hits) {
        if (hit.bytes) {
            std::cout << hit.format << ' ' << hit.bytes->offset << ' '
                      << hit.bytes->length << ' ' << cybinarylab::sha256(source, *hit.bytes) << '\n';
        }
    }
    return result.complete ? 0 : 2;
}
```

Les extensions optionnelles utilisent des dépendances système ou installées dans un préfixe CMake. Les mêmes en-têtes fonctionnent dans chaque configuration. `pdf_available()` et `jpeg_available()` indiquent les fonctions disponibles à l’exécution. Le client et les dépendances dynamiques doivent utiliser une ABI C++ compatible, notamment sur Windows.

### Interpréter les résultats

- `Verification::structure` indique que le validateur a établi l’étendue dans la source. `include_unverified` expose aussi les simples signatures et les échecs de validation. Pour chaque entrée ZIP, la validation du contenu décompressé s’effectue à la lecture du membre.
- Les offsets sont relatifs au `ByteSource` fourni. Une `SliceSource` définit son propre zéro. Un flux reconstruit depuis les pixels peut être soumis à un nouveau `MemorySource`. Consigner son `BitProfile` pour reproduire l’extraction.
- Les résultats LSB, RS, JPEG et d’entropie sont des mesures. Interpréter les anomalies en fonction du support et des données de référence. L’entropie élevée est compatible avec des données compressées ou chiffrées.
- Utiliser une source stable pendant toute l’analyse. Les opérations longues acceptent un `std::stop_token`. Les erreurs de format, d’intégrité, d’E/S et de limite sont distinguées par `ErrorCode`. Les résultats de balayage indiquent si une limite de nombre de candidats ou de résultats a interrompu la recherche.

Un PDF est identifié par signature dans le balayage brut. Son inventaire de pièces jointes passe par l’API qpdf. Les ZIP multivolumes et les membres chiffrés nécessitent un autre outil. Les plafonds de `ParseLimits` sont configurables pour les répertoires ZIP64 volumineux. Pour un membre copié avec `copy_zip_entry`, publier la destination seulement après le retour de l’appel, puisque le contrôle CRC se termine après l’écriture.

### API hexadécimale

L’en-tête `cybinarylab/hex.hpp` travaille en lecture seule sur des plages `ByteSource` à offsets 64 bits. Il convient aux fichiers, buffers, sous-plages et fichiers reconstruits.

```cpp
using namespace cybinarylab;

const auto pattern = parse_hex_pattern("50 4B ?? ?4");
const auto matches = find_hex(source, source.extent(), pattern, {.max_hits = 128});
for (const auto& hit : matches.hits) {
    const auto value = inspect_integer(source, hit, ByteOrder::little_endian);
    // hit.offset localise la sélection et value contient les deux interprétations.
}
```

- La recherche accepte `??` pour un octet entier, `?4` ou `4?` pour un demi-octet, et un masque par octet via `HexPattern`. Elle conserve les occurrences chevauchantes et traverse les limites de blocs.
- L’inspecteur lit des entiers signés et non signés de 1 à 8 octets et des flottants IEEE 754 de 32 ou 64 bits dans l’ordre choisi. L’inspection texte renvoie de l’UTF‑8 à partir d’ASCII, UTF‑8, UTF‑16LE ou UTF‑16BE. Chaque séquence invalide remplacée par U+FFFD est accompagnée de sa plage d’origine. [Spécification Unicode](https://www.unicode.org/versions/Unicode17.0.0/core-spec/chapter-3/)
- Le diff fournit des plages dans chaque source et distingue remplacements, insertions et suppressions. `DiffMode::aligned` compare à positions relatives égales. Le mode par défaut cherche des séquences d’octets égales dans une fenêtre bornée pour réaligner les deux entrées. Il peut regrouper de courtes zones égales dans un remplacement quand aucun point de réalignement n’est trouvé.
- `annotate_detection` transforme une détection en arbre de plages. Les structures PNG, BMP, WAV et ZIP/ZIP64 validées donnent accès à leurs champs et blocs. `project_annotations` annote aussi un arbre fourni par l’application. Les plages restent relatives à la vue d’analyse et `source_extents` les rattache à la source racine à travers les `SliceSource` et `FragmentSource` imbriquées.

Les résultats de recherche et de diff indiquent si la limite de correspondances ou de différences a interrompu l’opération. Le mode de comparaison, les tailles de fenêtre et les plafonds de lecture sont configurables.

### Analyse d’exécutables avec LIEF

Activer `CYBINARYLAB_WITH_LIEF` et fournir le préfixe du SDK LIEF 1.x via `CMAKE_PREFIX_PATH` ou le répertoire de son `LIEFConfig.cmake` via `LIEF_DIR`. Le paquet de base expose `lief_available()` pour détecter la présence du backend. La bibliothèque s’appuie sur les cibles installées du SDK. Pour le SDK statique Windows officiel 1.0.0, utiliser une compilation Release avec `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` et le même runtime dans l’application consommatrice. [SDK LIEF](https://lief.re/doc/latest/installation.html)

```cpp
#include <cybinarylab/executable.hpp>

const auto executable = cybinarylab::inspect_executable(source, source.extent());
for (const auto& image : executable.images) {
    if (image.entry_point) {
        const auto offsets = cybinarylab::va_to_file_offset(image, *image.entry_point);
        // Les offsets se lisent dans la source d'origine.
    }
}
```

- **PE** expose les imports par nom et par ordinal, les imports différés, les symboles COFF présents et les exports. Les adresses incluent la base préférée de l’image.
- **ELF** expose les dépendances dynamiques et les symboles statiques et dynamiques. Un import versionné indique le fournisseur lorsque l’entrée de version le précise. La conversion utilise les segments `PT_LOAD`.
- **Mach‑O** expose les bibliothèques dépendantes, les liaisons dynamiques et les symboles, dont ceux du trie d’exports. Les fichiers universels donnent une image par architecture, avec des offsets relatifs à la source entière. La conversion utilise les segments et tient compte des sections à remplissage zéro.

Les conversions renvoient toutes les correspondances dédupliquées. Une adresse réservée en mémoire sans octets associés ne donne aucune correspondance. Les objets relocatables conservent leurs sections et leurs valeurs de symboles, avec une carte d’adresses de chargement vide. Les limites configurables portent sur la taille des entrées, le nombre d’images et le nombre de résultats normalisés. Les tests utilisent des fixtures synthétiques générées par `tests/fixtures/executable/generate.py`.

### Désassemblage avec Capstone

Fournir les préfixes des deux SDK dans `CMAKE_PREFIX_PATH`, ou renseigner `LIEF_DIR` et `capstone_DIR` avec les répertoires de leurs fichiers de configuration CMake. Compiler Capstone avec le texte des instructions activé (`CAPSTONE_BUILD_DIET=OFF`). Si CyBinaryLab est dynamique et que Capstone est statique, utiliser une compilation Capstone avec `CMAKE_POSITION_INDEPENDENT_CODE=ON` sur les plateformes qui l’exigent. [Capstone 5.0.7](https://github.com/capstone-engine/capstone/releases/tag/5.0.7)

```sh
cmake -S . -B build -DCYBINARYLAB_WITH_LIEF=ON -DCYBINARYLAB_WITH_CAPSTONE=ON
cmake --build build
```

```cpp
#include <cybinarylab/disassembly.hpp>

using namespace cybinarylab;

const auto executable = inspect_executable(source, source.extent());
for (std::size_t i = 0; i < executable.images.size(); ++i) {
    const auto& image = executable.images[i];
    for (std::size_t j = 0; j < image.sections.size(); ++j) {
        const auto& section = image.sections[j];
        if (!section.executable || !section.file_bytes) continue;

        const auto page = disassemble_section(source, executable, i, j, {.max_instructions = 128});
        for (const auto& instruction : page.instructions) {
            // file_bytes.offset, virtual_address, bytes, mnemonic, operands
        }
    }
}
```

- LIEF reconnaît les sections grâce à `IMAGE_SCN_MEM_EXECUTE` en PE, `SHF_EXECINSTR` en ELF et aux attributs d’instructions `S_ATTR_PURE_INSTRUCTIONS` et `S_ATTR_SOME_INSTRUCTIONS` en Mach‑O. En PE, la plage de lecture est bornée par la taille virtuelle de la section.
- Le mode est sélectionné à partir de l’architecture de l’image. CyBinaryLab prend en charge x86, x86‑64, AArch64, ARM/Thumb et RISC‑V 32/64 en ELF. Pour un ELF ou Mach‑O ARM 32 bits, sélectionner `ArmMode::arm` ou `ArmMode::thumb` pour chaque plage homogène. En Thumb, commencer la plage en dehors d’un bloc `IT` pour préserver son contexte.
- Les offsets sont ceux du `ByteSource` fourni, y compris dans les conteneurs Mach‑O universels. Les adresses virtuelles correspondent à l’adresse préférée avant ASLR. Elles restent vides pour les objets relocatables.
- La lecture suit l’ordre des octets de la plage. Une section peut aussi contenir des données. Le décodage s’arrête au premier octet indécodable ou à une limite. `reason` indique la cause et `next_offset` localise le premier octet restant. Pour reprendre après une limite, utiliser cet offset comme début de `DisassemblyOptions::range` et conserver la fin de la plage initiale. Le plafond `max_bytes` s’applique aux instructions retournées. La lecture peut anticiper jusqu’à 14 octets dans la plage pour vérifier une instruction à la limite.
- `capstone_available()` indique si le backend avec texte est présent. L’architecture doit aussi être activée dans le SDK Capstone. L’API accepte un `ExecutableInfo` fourni par l’appelant, avec la même convention de coordonnées que LIEF.

### Catalogue PRONOM

Le dépôt contient les fichiers officiels complets **binaires v125** et **conteneurs v38**, avec 2 571 notices de format. `PronomCatalog` accepte aussi une autre paire d’instantanés dans un répertoire donné. Le paquet CMake définit `CyBinaryLab_PRONOM_DIR` pour pointer vers les données installées. [Provenance et licence des données](../data/pronom/NOTICE.md)

```cpp
const cybinarylab::PronomCatalog catalog(catalog_directory);
const cybinarylab::DroidRuntime droid{java_executable, command_line_jar, {}};
const auto report = catalog.identify(source, source.extent(), droid);
```

La consultation du catalogue fonctionne directement en C++20. L’identification complète s’appuie sur le moteur officiel DROID, vérifié avec la version 6.9.14. Fournir le chemin absolu d’un exécutable Java local et le JAR de ligne de commande avec le dossier `lib/` de sa distribution. L’appel travaille sur une copie temporaire supprimée en fin de traitement et utilise les deux instantanés fournis. Des limites de mémoire, de taille et de durée sont configurables. Une extension peut être transmise explicitement pour permettre les résultats fondés sur l’extension. Les consultations par PUID et extension fonctionnent sans Java. [DROID 6.9.14](https://github.com/digital-preservation/droid/releases/tag/6.9.14)

Pour activer les tests d’intégration DROID, configurer `CYBINARYLAB_TEST_DROID_JAVA` et `CYBINARYLAB_TEST_DROID_JAR` avec les chemins locaux.

### Reconstruction de fragments

Pour une image disque avec une géométrie connue, chercher les en-têtes avec `find_fragment_headers` puis appeler `recover_fragmented_blocks` sur la zone pertinente. Utiliser `recover_fragments` lorsque les plages candidates proviennent d’un système de fichiers ou d’une analyse préalable. L’option `expected_length` aide à borner une recherche lorsque la taille logique est connue.

Chaque résultat contient une carte des plages source dans l’ordre logique et le SHA-256 de l’objet reconstruit. Pour l’export, construire un `FragmentSource` à partir des plages physiques dans l’ordre retourné et le passer à `copy_bytes`. Les CRC des blocs PNG et des membres ZIP/ZIP64 servent à éliminer les assemblages incohérents. BMP et WAV n’offrent ici qu’une validation de structure et demandent `allow_structure_only`. Plusieurs assemblages valides peuvent être retournés, même s’ils produisent le même SHA-256. La recherche est bornée et se limite à la géométrie, aux plages et au nombre de fragments fournis.

### Fuzzing

`-DCYBINARYLAB_BUILD_FUZZERS=ON` construit une cible par famille d’analyseurs (ZIP, images, signatures, échantillons, hexadécimal, texte, diff, fragments, volumes, règles et, avec LIEF, exécutables). Le mode `replay`, par défaut, rejoue un corpus de graines sous ctest ; le mode `libfuzzer` utilise libFuzzer et ASan de MSVC 2022 ou de Clang. Voir [tests/fuzz/README.md](../tests/fuzz/README.md).

## Modules et modèles IA

`AnalysisPipeline` accepte des implémentations C++ de `Analyzer`. Un module reçoit une source, une plage et un cache facultatif. Il peut retourner `AnalysisStatus::model_required` avec les `ModelAsset` nécessaires.

L’application hôte choisit son catalogue de modèles et fournit à `ModelStore::install` un transport qui ouvre un flux HTTPS. Le cache compare la taille et le SHA-256 au catalogue avant de publier le fichier. `ModelStore::find` vérifie de nouveau l’intégrité avant de retourner son chemin au module. Le catalogue doit provenir d’une source de confiance.

Les modules peuvent apporter leur moteur d’inférence et l’hôte installe leurs modèles séparément. La bibliothèque de base fonctionne sans réseau. Les tests utilisent des données synthétiques.

## Licences

- CyBinaryLab est fourni sous [licence MIT](../LICENSE).
- [miniz 3.1.0](https://github.com/richgel999/miniz/tree/174573d60290f447c13a2b1b3405de2b96e27d6c) et [PicoSHA2](https://github.com/okdshin/PicoSHA2/tree/161cb3fc4170fa7a3eca9e582cebd27cc4d1fe29) sont embarqués avec leurs notices MIT. Seul le décodeur DEFLATE de miniz est compilé.
- Le lecteur XML embarque pugixml 1.15 sous licence MIT. DROID est un moteur externe sous BSD-3-Clause. [pugixml](https://github.com/zeux/pugixml/tree/ee86beb30e4973f5feffe3ce63bfa4fbadf72f38) · [Licence DROID](https://github.com/digital-preservation/droid/blob/develop/LICENSE)
- Le backend d’exécutables utilise LIEF sous licence Apache-2.0. [Licence LIEF](https://github.com/lief-project/LIEF/blob/1.0.0/LICENSE)
- Capstone est une dépendance optionnelle sous BSD-3-Clause. Quand le backend est activé, le paquet installe les notices Capstone 5.0.7 et LLVM. [Licence Capstone](../third_party/capstone/LICENSE.TXT) · [Notice LLVM](../third_party/capstone/LICENSE_LLVM.TXT)
- L’extension PDF utilise [qpdf sous Apache-2.0](https://qpdf.readthedocs.io/en/stable/license.html). Les distributions qui activent l’extension JPEG doivent conserver les [notices de la libjpeg utilisée](https://github.com/libjpeg-turbo/libjpeg-turbo/blob/3.1.3/LICENSE.md). This software is based in part on the work of the Independent JPEG Group.
