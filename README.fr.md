<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel utilisateur</a><br>
      <a href="https://github.com/MrMybal/CyBinaryLAB">Dépôt</a><br><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"><strong>CyBinaryLab</strong></td>
    <td width="300" align="right" valign="top">
      <sub>Licence</sub><br><a href="LICENSE"><strong>MIT</strong></a><br>
      <sub>Version</sub><br><a href="VERSION.fr.md"><strong>0.5.0</strong></a>
    </td>
  </tr>
</table>

# CyBinaryLab

CyBinaryLab est une bibliothèque C++20 et un espace de travail pour l’analyse forensique de fichiers et de flux binaires. Identifiez un fichier à partir de ses octets, inspectez des plages précises, récupérez des artefacts imbriqués et comparez des preuves.

## Choisir une intégration

| Composant | Utilisation |
|---|---|
| `CyBinaryLab::CyBinaryLab` | Analyse hors ligne de fichiers, de tampons, de sous-plages et de plages reconstruites via `ByteSource`. |
| `CyBinaryLab::UI` | [Panneaux CyUI](ui/README.md) réutilisables pour l’inspection hexadécimale, le triage, les artefacts, la comparaison et les exécutables. |
| `CyBinaryLabApp` et `CyBinaryLabMcp` | [Application autonome](app/README.md), chat sur les preuves ouvertes et serveur MCP CyToolsCore en stdio. |

Le moteur couvre la reconnaissance de signatures, le carving PNG/BMP/WAV et ZIP/ZIP64, la reconstruction de fragments, la recherche hexadécimale à jokers, l’inspection de valeurs, le diff binaire, l’entropie et l’analyse par plans de bits. Il lit aussi les tables de partitions MBR/GPT et les volumes FAT (fichiers supprimés compris), calcule MD5, SHA-1 et SHA-256, applique des règles YARA (sous-ensemble natif) et signale les indicateurs suspects des exécutables. Le catalogue PRONOM fourni permet les recherches par PUID et extension. La reconnaissance complète DROID utilise une installation locale de Java et de DROID.

Activez LIEF et Capstone pour inspecter les images PE, ELF et Mach-O et désassembler les sections exécutables avec leurs offsets et adresses virtuelles. Les pièces jointes PDF et les coefficients JPEG disposent aussi de backends optionnels. Le [corpus d’essai](tests/corpus/LIRE-MOI.md) contient des documents en français, un fichier dont l’extension a été modifiée et des exercices de chiffrement de type César.

---

## Installation

Utilisez CMake 3.21 ou plus récent et un compilateur C++20 pour la bibliothèque. Pour l’application autonome, utilisez CMake 3.24 ou plus récent et les dépendances du [guide de compilation](app/README.md). Pour lire le manuel hors ligne, ouvrez `Documentation/Documentation.html` dans le dépôt ou choisissez **Aide → Manuel utilisateur** dans l’application.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix out/cybinarylab
```

Passez le préfixe d’installation dans `CMAKE_PREFIX_PATH` du projet consommateur.

```cmake
find_package(CyBinaryLab 0.5 CONFIG REQUIRED)
target_link_libraries(mon_application PRIVATE CyBinaryLab::CyBinaryLab)
```

La [référence de la bibliothèque](docs/library.fr.md) contient des exemples d’API, la configuration des backends et les limites du carving et du désassemblage. Les [notes de version](VERSION.fr.md) précisent les plateformes vérifiées et la compatibilité.

---

## Licence

CyBinaryLab est disponible sous [licence MIT](LICENSE).

| Composant | Licence ou notice | Utilisation |
|---|---|---|
| miniz, PicoSHA2, pugixml | [MIT](third_party/miniz/LICENSE) · [PicoSHA2](third_party/picosha2/LICENSE) · [pugixml](third_party/pugixml/LICENSE.md) | Décompression DEFLATE, SHA-256 et lecture XML embarqués |
| Données PRONOM et DROID | [Notice PRONOM](data/pronom/NOTICE.md) · [DROID BSD-3-Clause](https://github.com/digital-preservation/droid/blob/develop/LICENSE) | Catalogue fourni et moteur de signatures externe |
| LIEF, Capstone | [Apache-2.0](third_party/lief/LICENSE.txt) · [BSD-3-Clause](third_party/capstone/LICENSE.TXT) · [Notice LLVM](third_party/capstone/LICENSE_LLVM.TXT) | Analyse optionnelle des exécutables |
| qpdf, libjpeg | [Apache-2.0](https://qpdf.readthedocs.io/en/stable/license.html) · [Notices libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo/blob/3.1.3/LICENSE.md) | Backends PDF et JPEG optionnels. This software is based in part on the work of the Independent JPEG Group. |
| SDL3, CyUI, CyToolsCore, CyMCPSDK | [SDL zlib](https://github.com/libsdl-org/SDL/blob/main/LICENSE.txt) · [CyUI MIT](https://github.com/MrMybal/CyUI/blob/e8ccec0a96ed820fc46e86059e010efafcef687e/LICENSE) · [CyToolsCore MIT](https://github.com/MrMybal/CyToolsCore/blob/main/LICENSE) · [CyMCPSDK MIT](https://github.com/MrMybal/CyMCPSDK/blob/main/LICENSE) | Application autonome optionnelle. L’installation inclut les notices du runtime dans `LICENCES/`. |
| CyDoc | [MIT](Documentation/DocData/assets/CyDoc-LICENSE.txt) | Lecteur du manuel hors ligne |
