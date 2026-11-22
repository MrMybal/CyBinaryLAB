# CyBinaryLab UI

Module C++20 sous licence MIT pour intégrer les vues forensiques de CyBinaryLab dans une application CyUI. Les widgets se dessinent dans une fenêtre Dear ImGui ouverte par l’hôte. Chaque panneau possède son état de navigation. L’hôte fournit les sources, exécute les analyses et publie les résultats.

## Intégration CMake

Ajouter `ui/` comme sous-projet après CyBinaryLab et CyUI. `CyBinaryLab::UI` réutilise la cible `CyUI::Core` de l’hôte et, à travers elle, la même instance de Dear ImGui.

```cmake
find_package(CyBinaryLab 0.5 CONFIG REQUIRED)

# Si CyUI fait déjà partie du projet, réutiliser sa cible CyUI::Core.
set(CYUI_IMGUI_TARGET MyAppImGui)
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

`draw_workspace` regroupe les vues. L’hôte peut aussi intégrer séparément `draw_hex_view`, `draw_artifacts_view`, `draw_triage_view`, `draw_executable_view`, `draw_disassembly_view` et `draw_diff_view`. Les lignes sélectionnables des vues de résultats indiquent leur plage dans la source. `WorkspaceState::reveal(range)` ouvre la vue hexadécimale sur une plage fournie par l’hôte. Dans la grille, Maj + clic étend la sélection.

| Vue | Contenu |
|---|---|
| Hexadécimal | Octets et ASCII par pages de 256 octets, navigation sur offsets 64 bits, recherche à jokers et inspecteur entier/flottant avec ordre des octets. |
| Artefacts | Signatures, carving contigu, niveau de validation, annotations et plages des reconstructions fragmentées fournies. |
| Triage | Fenêtres d’entropie, chaînes ASCII et résultats bit/RS de stéganalyse fournis. |
| Exécutable | Sélection de l’architecture pour un Mach-O universel, sections, imports, symboles et plages fichier/VA. |
| Désassemblage | Octets exacts, offset, VA, mnémonique et opérandes par instruction, avec reprise après une limite. |
| Comparaison | Insertions, suppressions et remplacements avec les plages des deux sources. |

## Traiter les demandes

`draw_workspace` renvoie une demande typée lors d’une action. Traiter l’analyse hors de la frame, puis publier des résultats immuables dans `WorkspaceData` sur le thread de rendu. La lecture de la page hexadécimale est synchrone et mise en cache. Elle demande au plus 263 octets, dont sept octets d’avance pour l’inspecteur.

| Demande | Appel côté hôte | Résultat à publier |
|---|---|---|
| `HexSearchRequest` | `find_hex(source, request.range, request.pattern)` | `search` |
| `AnalyzeRequest` signatures | `SignatureScanner::scan` | `signatures` |
| `AnalyzeRequest` triage | `entropy` et `find_ascii_strings` | `entropy`, `strings` |
| `AnalyzeRequest` exécutable | `inspect_executable` | `executable` |
| `AnalyzeRequest` comparaison | `diff_bytes` avec la seconde source et sa plage choisies dans l’hôte | `diff` |
| `DisassembleRequest` | `disassemble_section(source, executable, request.image_index, request.section_index, request.options)` | `disassembly`, avec les mêmes indices et `request.options.arm_mode` |

Passer `comparison_available = true` lorsqu’une seconde source est disponible. `busy` suspend les nouvelles demandes pendant le traitement et `error` affiche le message que l’hôte choisit de publier. L’hôte peut calculer les annotations, reconstructions et statistiques de stéganalyse à partir de ses propres sélections et options, puis les fournir au panneau.

Les pointeurs et les vues de `WorkspaceData` doivent rester valides pendant l’appel. Conserver la source tant que des analyses liées sont en cours, et écarter les résultats d’une source ou révision remplacée. Réinitialiser l’état si une source est réutilisée à la même adresse pour un autre document. Les offsets restent relatifs au `ByteSource` fourni et les plages de la colonne comparaison appartiennent à la seconde source.
