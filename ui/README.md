# CyBinaryLab UI

Module C++20 sous licence MIT pour intégrer les vues forensiques de CyBinaryLab dans une application CyUI. Les widgets se dessinent dans une fenêtre Dear ImGui ouverte par l’hôte. Chaque panneau possède son état de navigation. L’hôte fournit les sources, exécute les analyses et publie les résultats.

## Intégration CMake

Ajouter `ui/` comme sous-projet après CyBinaryLab et CyUI 1.3.0 ou plus récent. Activer `HexView` dans `CYUI_MODULES`. `CyBinaryLab::UI` réutilise la cible `CyUI::HexView` de l’hôte et la même instance de Dear ImGui.

```cmake
find_package(CyBinaryLab 0.5 CONFIG REQUIRED)

# Si CyUI fait déjà partie du projet, réutiliser sa cible CyUI::Core.
set(CYUI_IMGUI_TARGET MyAppImGui)
list(APPEND CYUI_MODULES HexView)
set(CYUI_BUILD_AUDIO OFF)
set(CYUI_BUILD_GALLERY OFF)
add_subdirectory(external/CyUI cyui)

add_subdirectory(external/CyBinaryLab/ui cybinarylab-ui)
target_link_libraries(MyApp PRIVATE CyBinaryLab::UI)
```

Pour construire CyBinaryLab depuis ses sources, remplacer `find_package` par `add_subdirectory(external/CyBinaryLab cybinarylab)` avant l’ajout de `ui/`. Pour compiler le module indépendamment avec le paquet CyBinaryLab installé, fournir son préfixe dans `CMAKE_PREFIX_PATH` et le chemin du dépôt CyUI dans `CYBINARYLAB_UI_CYUI_SOURCE_DIR`.

```sh
cmake -S ui -B build/ui -DCMAKE_PREFIX_PATH=/path/to/cybinarylab \
  -DCYBINARYLAB_UI_CYUI_SOURCE_DIR=/path/to/CyUI -DCYBINARYLAB_UI_BUILD_TESTS=ON
cmake --build build/ui
ctest --test-dir build/ui --output-on-failure
```

Sous Windows, compiler l’hôte, le module et les bibliothèques statiques avec le même runtime MSVC. Si le paquet CyBinaryLab statique utilise LIEF ou Capstone, fournir aussi les préfixes de leurs SDK. Les boutons d’inspection des exécutables et de désassemblage suivent respectivement `lief_available()` et `capstone_available()` dans le paquet utilisé.

## Dessiner les vues

Après la création du contexte ImGui, appliquer le thème et charger les polices avec `cyui::apply()` et `cyui::loadFonts()`. Appeler `cybinarylab::ui::register_translations()` pendant l’initialisation de l’application. L’anglais est la langue par défaut et `cyui::setLocale("fr")` sélectionne le français pour le contexte courant.

```cpp
#include <cybinarylab/ui/workspace.hpp>
#include <cyui/Core.h>

namespace forensic_ui = cybinarylab::ui;

// État persistant, un par panneau.
forensic_ui::WorkspaceState panel;

// Pendant une frame. `source` et `latest_scan` appartiennent à l’hôte.
forensic_ui::WorkspaceData view{};
view.source = &source;
view.signatures = latest_scan;
forensic_ui::Request request;
if (ImGui::Begin("Evidence")) {
    request = forensic_ui::draw_workspace("evidence", panel, view);
}
ImGui::End();
```

`draw_workspace` dessine l’espace de travail complet dans la fenêtre de l’hôte : une liste de pages à gauche, la page courante au centre et un inspecteur de sélection à droite. `WorkspaceLayout{.navigation = false}` retire la liste de pages pour un hôte qui la place dans sa propre barre latérale CyUI avec `draw_navigation(state, data)`. `WorkspaceLayout{.inspector = false}` retire l’inspecteur. `Ctrl+1` à `Ctrl+0` changent de page.

| Page | Contenu |
|---|---|
| Vue d’ensemble | Identification du format, incohérence d’extension, taille et SHA‑256, état de chaque analyse, constats principaux et profil d’entropie cliquable. |
| Dossier | Numéro de dossier, analyste, notes, signets sur des plages d’octets, chronologie et export du rapport (`HostAction::export_report`). |
| Vue hexadécimale | Défilement continu sur toute la source (lecture des seules lignes visibles), sélection à la souris, Maj + clic et clavier, champ d’offset hexadécimal, recherche hexa à jokers, texte ou UTF‑16 avec navigation F3 / Maj+F3, surlignage des signatures, différences et correspondances, repères dans la barre de défilement. **Actions de sélection** propose recherche, analyse, signet et export ; le clic droit copie les octets en hexa ou ASCII. L’hôte autonome ajoute la saisie hexadécimale ou `#décimale` avec Ctrl+G. |
| Artefacts | Signatures avec statut de validation, filtre, export des fichiers validés, arbre de structure, contenu des ZIP et pièces jointes des PDF avec extraction. |
| Chaînes | Chaînes ASCII filtrables avec longueur minimale et catégorie (URL, chemin, e‑mail, registre, module). |
| Entropie | Courbe cliquable, statistiques et régions à forte entropie. |
| Exécutable | Indicateurs (`assess_executable`), image, base, point d’entrée, sections, imports, symboles et bibliothèques filtrables. |
| Règles | Éditeur de règles YARA (sous-ensemble natif), exemples fournis, chargement d’un fichier et correspondances cliquables. |
| Volumes | Tables de partitions MBR/GPT et explorateur des volumes FAT avec filtre, entrées supprimées et export. |
| Désassemblage | Instructions avec offset, VA, octets, mnémonique et opérandes, reprise après une limite. |
| Comparaison | Résumé, liste des différences et aperçu octet par octet du bloc choisi. |
| Plans de bits | Formulaire canal/bit, statistiques bit/RS commentées et coefficients JPEG. |
| Carving | Zone, taille de bloc, fichiers reconstruits avec SHA‑256 et export. |

Les pages de résultats affichent une vue hexadécimale sous la liste, séparée par une poignée déplaçable : un clic sur une ligne sélectionne sa plage sans quitter la page. L’inspecteur décode la sélection en entiers 8 à 64 bits, flottants, binaire, heure Unix, date DOS, FILETIME, GUID et texte ASCII/UTF‑8/UTF‑16, et indique la section ou la structure qui la contient. Le sélecteur **Portée** de chaque page limite les analyses à la sélection.

`WorkspaceState::reveal(range)` sélectionne une plage. `focus_offset()` et `focus_search()` ouvrent la vue hexadécimale sur le champ correspondant. Si une nouvelle source peut réutiliser l’adresse de la précédente, appeler `forget_source()`.

Le manuel CyDoc 0.2.0 décrit [l’intégration des panneaux](../Documentation/Documentation.html#/fr/library/ui), [les analyses](../Documentation/Documentation.html#/fr/analysis) et [leurs limites](../Documentation/Documentation.html#/fr/troubleshooting/backends). Les mêmes sujets sont disponibles dans [l’édition anglaise](../Documentation/Documentation.html#/en/library/ui).

Les vues `draw_hex_view`, `draw_artifacts_view`, `draw_triage_view`, `draw_executable_view`, `draw_disassembly_view` et `draw_diff_view` restent disponibles pour composer une autre disposition. `draw_hex_view` reçoit des `HexHighlight`, affiche les octets avec `CyUI::HexView` et renvoie la commande choisie dans **Actions de sélection**.

## Traiter les demandes

`draw_workspace` renvoie une demande typée lors d’une action. Traiter l’analyse hors de la frame, puis publier des résultats immuables dans `WorkspaceData` sur le thread de rendu. La vue hexadécimale lit de façon synchrone les seules lignes visibles et les garde en cache ; l’inspecteur lit au plus 256 octets au début de la sélection.

| Demande | Appel côté hôte | Résultat à publier |
|---|---|---|
| `HexSearchRequest` | `find_hex(source, request.range, request.pattern)` | `search` |
| `AnalyzeRequest` signatures | `SignatureScanner::scan` | `signatures`, `annotations` |
| `AnalyzeRequest` triage | `entropy` et `find_ascii_strings` | `entropy`, `strings` |
| `AnalyzeRequest` exécutable | `inspect_executable` | `executable`, ou `executable_note` |
| `AnalyzeRequest` comparaison | `diff_bytes` avec la seconde source | `diff` |
| `AnalyzeRequest` empreintes | `digests` | `md5`, `sha1`, `sha256` |
| `AnalyzeRequest` complète | Empreinte, signatures, triage puis exécutable, en file | les champs ci-dessus |
| `DisassembleRequest` | `disassemble_section(source, executable, request.image_index, request.section_index, request.options)` | `disassembly`, avec les mêmes indices et `request.options.arm_mode` |
| `BitPlaneRequest` | `decode_samples`, `bit_statistics` et, pour le bit 0 d’une image, `rs_statistics` | `steganalysis` |
| `CarveRequest` | `find_fragment_headers` puis `recover_fragmented_blocks` | `fragments` |
| `AnalyzeRequest` partitions | `inspect_partitions` | `partitions`, `partitions_scanned` |
| `ArchiveRequest` | `inspect_zip` | `archive` |
| `PdfRequest` | `inspect_pdf` | `pdf`, `pdf_range` |
| `VolumeRequest` | `inspect_fat` | `volume` |
| `RulesRequest` | `RuleSet(source).scan(...)` | `rule_matches`, `rules_name` |
| `JpegRequest` | `read_jpeg_coefficients` et `jpeg_coefficient_statistics` | `jpeg` |
| `ExportRequest` | Choisir un fichier puis y écrire les plages dans l’ordre, le membre ZIP (`zip_entry`, avec contrôle du CRC) ou la pièce jointe PDF (`pdf_attachment`) | — |
| `BookmarkRequest`, `CaseRequest` | Mettre à jour le dossier tenu par l’hôte | `case_file` |
| `HostAction` | Ouvrir une source, choisir ou fermer la comparaison, charger des règles (`set_rules`), exporter le rapport | — |

Renseigner aussi `source_name`, `identity` (formats reconnus au début de la source), `comparison` et `comparison_name`. `busy`, `activity` et `queued` décrivent l’analyse en cours ; `error` affiche le message que l’hôte choisit de publier.

Les pointeurs et les vues de `WorkspaceData` doivent rester valides pendant l’appel. Conserver la source tant que des analyses liées sont en cours, et écarter les résultats d’une source ou révision remplacée. Les offsets restent relatifs au `ByteSource` fourni et les plages de la colonne comparaison appartiennent à la seconde source.
