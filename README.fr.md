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
      <sub>Version</sub><br><a href="VERSION.fr.md"><strong>0.5.2</strong></a>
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

## Téléchargements — 0.5.2

Téléchargez depuis la [release 0.5.2](https://github.com/MrMybal/CyBinaryLAB/releases/tag/v0.5.2) :

| Système | Installateur | Portable |
|---|---|---|
| Windows x64 | [Setup EXE](https://github.com/MrMybal/CyBinaryLAB/releases/download/v0.5.2/CyBinaryLab-0.5.2-win-x64-setup.exe) | [ZIP complet](https://github.com/MrMybal/CyBinaryLAB/releases/download/v0.5.2/CyBinaryLab-0.5.2-win-x64-portable.zip) |
| Linux x64 · Ubuntu 24.04+ | [Setup RUN](https://github.com/MrMybal/CyBinaryLAB/releases/download/v0.5.2/CyBinaryLab-0.5.2-linux-x64-setup.run) · [Paquet DEB](https://github.com/MrMybal/CyBinaryLAB/releases/download/v0.5.2/CyBinaryLab-0.5.2-linux-x64.deb) | [ZIP complet](https://github.com/MrMybal/CyBinaryLAB/releases/download/v0.5.2/CyBinaryLab-0.5.2-linux-x64-portable.zip) |

Vérifiez les téléchargements avec `SHA256SUMS.txt` de cette release. La confiance repose explicitement sur GitHub, HTTPS et SHA-256, sans signature cryptographique de release. Le dépôt de distribution est public : les téléchargements et recherches manuelles dans l’application ne nécessitent aucune authentification GitHub. Les recherches automatiques restent désactivées dans ces binaires inchangés ; utilisez **Aide → Rechercher des mises à jour…**. Aucun jeton n’est embarqué.

**Depuis la 0.5.0 ou un build Ed25519 ?** Une mise à jour ordinaire refuse ce changement de confiance. Suivez la [migration conservant les données](Documentation/Documentation.html#/fr/overview/updates) : fermez l’application, sauvegardez ses données, désinstallez l’ancienne version en conservant les données, puis installez la 0.5.2 à neuf. Pour une copie portable, extrayez dans un dossier distinct et transférez uniquement `UserData/`.

Les installateurs Windows EXE et Linux RUN proposent un dossier nommé **CyBinaryLab** : `%LOCALAPPDATA%/Programs/CyBinaryLab` sous Windows et `~/.local/opt/CyBinaryLab` sous Linux. Vous pouvez choisir une autre destination accessible en écriture dans le setup ; Program Files n’est pas imposé. Le DEB conserve son emplacement système géré par APT ; choisissez RUN pour personnaliser le dossier Linux.

Consultez [l’installation et le déplacement](Documentation/Documentation.html#/fr/overview/workspace) avant de changer un dossier installé.

## Documentation

Les paquets sont préparés pour Windows x64 et Linux x64 : `*-setup.exe` / `*-setup.run` / `*.deb` pour l’installation et `*-portable.zip` pour une copie extraite. Lancez l’application portable depuis `bin/` ; ses réglages, dossiers et conversations restent dans `UserData/`. Le build Linux cible Ubuntu 24.04 ou plus récent, avec libcurl et un bureau X11 ou Wayland. Consultez [l’installation et l’usage portable](Documentation/Documentation.html#/fr/overview/workspace).

Le [manuel anglais](Documentation/Documentation.html#/en/overview) et le [manuel français](Documentation/Documentation.html#/fr/overview) complets utilisent **CyDoc 0.2.0** ([9837f81](https://github.com/MrMybal/CyDoc/tree/9837f81)). Ouvrez le HTML localement ou appuyez sur **F1** dans l’application. Conservez le dossier `Documentation/` complet ; la lecture ne demande ni Node.js ni serveur web.

| Point de départ | Guide |
|---|---|
| Première investigation | [Identifier un PDF déguisé, annoter son en-tête et exporter un rapport](Documentation/Documentation.html#/fr/quickstart) |
| Tâches courantes | [Analyser et comparer](Documentation/Documentation.html#/fr/analysis) · [Tenir un dossier](Documentation/Documentation.html#/fr/case) |
| Connexions et intégration | [Chat IA](Documentation/Documentation.html#/fr/chat) · [MCP](Documentation/Documentation.html#/fr/mcp) · [C++20 et CyUI](Documentation/Documentation.html#/fr/library) |
| En cas de problème | [Dépannage](Documentation/Documentation.html#/fr/troubleshooting) |

Les sources et instructions de génération sont dans [.CyDocBuild/](.CyDocBuild/README.md). Les consignes pour les assistants restent séparées dans [DocAI.md](Documentation/DocAI.md).

---

## Licence

CyBinaryLab est disponible sous [licence MIT](LICENSE).

| Composant | Licence ou notice | Utilisation |
|---|---|---|
| miniz, PicoSHA2, pugixml | [MIT](third_party/miniz/LICENSE) · [PicoSHA2](third_party/picosha2/LICENSE) · [pugixml](third_party/pugixml/LICENSE.md) | Décompression DEFLATE, SHA-256 et lecture XML embarqués |
| Données PRONOM et DROID | [Notice PRONOM](data/pronom/NOTICE.md) · [DROID BSD-3-Clause](https://github.com/digital-preservation/droid/blob/develop/LICENSE) | Catalogue fourni et moteur de signatures externe |
| LIEF, Capstone | [Apache-2.0](third_party/lief/LICENSE.txt) · [BSD-3-Clause](third_party/capstone/LICENSE.TXT) · [Notice LLVM](third_party/capstone/LICENSE_LLVM.TXT) | Analyse optionnelle des exécutables |
| qpdf, libjpeg | [Apache-2.0](https://qpdf.readthedocs.io/en/stable/license.html) · [Notices libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo/blob/3.1.3/LICENSE.md) | Backends PDF et JPEG optionnels. This software is based in part on the work of the Independent JPEG Group. |
| SDL3, CyUI, CyToolsCore, CyMCPSDK | [SDL zlib](https://github.com/libsdl-org/SDL/blob/main/LICENSE.txt) · [CyUI MIT](https://github.com/MrMybal/CyUI/blob/1e9ed1f5fb6981fb54644184766c44a3cb93691e/LICENSE) · [CyToolsCore MIT](https://github.com/MrMybal/CyToolsCore/blob/main/LICENSE) · [CyMCPSDK MIT](https://github.com/MrMybal/CyMCPSDK/blob/main/LICENSE) | Application autonome optionnelle. L’installation inclut les notices du runtime dans `LICENCES/`. |
| CyDoc | [MIT](Documentation/DocData/assets/CyDoc-LICENSE.txt) | Lecteur du manuel hors ligne |
