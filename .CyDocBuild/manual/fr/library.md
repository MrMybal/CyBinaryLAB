---
id: library
title: Intégrer la bibliothèque C++20
description: Lier la bibliothèque, utiliser ByteSource et sélectionner les backends optionnels.
section: Intégration
order: 40
previous: mcp
next: troubleshooting
sourceRevision: 3
---

## Compiler et lier {#build}

Utilisez CMake 3.21 ou plus récent et un compilateur C++20. Compilez et installez le moteur, puis ajoutez son préfixe d’installation à `CMAKE_PREFIX_PATH` dans le projet consommateur.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cmake --install build --config Release --prefix out/cybinarylab
```

```cmake
find_package(CyBinaryLab 0.5 CONFIG REQUIRED)
target_link_libraries(my_application PRIVATE CyBinaryLab::CyBinaryLab)
```

La même cible fonctionne avec `add_subdirectory`. Un hôte CyUI peut ajouter le module séparé `ui/` et lier `CyBinaryLab::UI`. L’application autonome nécessite également SDL3 et CyToolsCore. Le fichier `app/README.md` du dépôt source contient ses instructions de compilation complètes ; `ui/README.md` décrit l’intégration des panneaux.

## Utiliser les sources et plages {#sources}

`FileSource` lit un fichier, `MemorySource` lit un tampon, `SliceSource` expose une sous-plage et `FragmentSource` présente dans l’ordre logique des plages physiquement séparées. Conservez les offsets d’origine et utilisez `sha256` pour consigner une preuve ou un artefact reconstruit.

```cpp
#include <cybinarylab/cybinarylab.hpp>

const cybinarylab::FileSource source(input_path);
const cybinarylab::SignatureScanner scanner;
const auto artifacts = scanner.scan(source, source.extent());
```

Le scanner natif reconnaît les signatures et valide les structures PNG, BMP, WAV, ZIP et ZIP64 prises en charge. `inspect_zip` inventorie les entrées d’une archive. Lire ou copier une entrée vérifie son CRC. Le catalogue PRONOM fourni permet les recherches par PUID ou extension. La reconnaissance complète des signatures DROID nécessite Java et une distribution DROID locale.

`digests` renvoie MD5, SHA-1 et SHA-256 en une passe. `inspect_partitions` lit les tables MBR et GPT, et `inspect_fat` liste les fichiers des volumes FAT avec leurs étendues dans la source, entrées supprimées comprises. `RuleSet` applique un sous-ensemble natif du langage YARA, et `assess_executable` transforme un exécutable inspecté en indicateurs classés.

## Activer les backends optionnels {#optional}

Utilisez `CYBINARYLAB_WITH_LIEF` pour les métadonnées d’exécutables et la conversion d’adresses, puis `CYBINARYLAB_WITH_CAPSTONE` pour décoder les instructions. Fournissez les paquets CMake correspondants. `CYBINARYLAB_WITH_QPDF` active l’inspection des pièces jointes PDF et `CYBINARYLAB_WITH_JPEG` active l’analyse des coefficients JPEG. Le moteur de base fonctionne hors ligne. Les hôtes utilisant des modèles IA optionnels fournissent leur catalogue et leur transport de téléchargement.

## Intégrer les panneaux CyUI {#ui}

Utilisez CyUI 1.3.0 ou plus récent, activez son module **HexView** et liez `CyBinaryLab::UI`. Les panneaux partagent le contexte Dear ImGui de l’hôte. Le chat autonome nécessite aussi **DocumentViews**. Gardez un compilateur et un runtime compatibles entre l’hôte, les panneaux et les bibliothèques statiques.

`WorkspaceState` contient la navigation et la sélection ; `WorkspaceData` fournit la source courante et les résultats d’analyse. Appelez `draw_workspace` pendant le rendu, traitez la `Request` renvoyée en dehors de la frame, puis publiez les résultats sur le thread de rendu. Conservez la source et toutes les données référencées pendant chaque appel de dessin. Consultez [le dépannage des backends optionnels](doc:troubleshooting#backends) lorsqu’un panneau ne peut pas exécuter une analyse.
