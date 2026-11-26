# CyBinaryLab autonome

Le dépôt fournit trois points d’intégration.

| Besoin | Cible CMake |
|---|---|
| Moteur C++20 | `CyBinaryLab::CyBinaryLab` |
| Panneaux à intégrer dans une application CyUI | `CyBinaryLab::UI` dans `ui/` |
| Application native et serveur MCP local | `CyBinaryLabApp` et `CyBinaryLabMcp` dans `app/` |

## Compiler l’application

Activer `CYBINARYLAB_BUILD_APP` avec CMake 3.24 ou plus récent. Fournir CyUI, SDL 3.4 ou plus récent et le paquet natif **CyToolsCommunication 0.14.1** de CyToolsCore. Le SDK natif embarqué par CyToolsCore gère le transport MCP. Le chat utilise le composant fournisseur et panneau `ChatUI` de ce même CyMCPSDK. L’option `CYBINARYLAB_APP_WITH_CHAT`, activée par défaut, sélectionne aussi `DocumentViews` dans CyUI. Si l’hôte fournit déjà `CyUI::Core`, activer `DocumentViews` dans `CYUI_MODULES`.

Voici une compilation depuis des dépôts locaux. Utiliser le même compilateur et le même réglage de runtime sur Windows. L’exemple utilise Release et `MultiThreaded` pour permettre l’ajout du SDK LIEF statique officiel. Utiliser CyMCPSDK à partir du commit `34d4bcae126bc83d1a2925b5047dac36e3d09d92` indiqué dans `CyToolsCore/Native/dependency.json`, ou un descendant compatible. Le montage vérifié utilise CyMCPSDK 0.7.2, révision `e562c731a146d599e3404718ea8414bb5b96b66d`.

Compiler ChatUI et CyBinaryLab avec le même checkout CyUI. La révision CyUI vérifiée est [`e8ccec0a96ed820fc46e86059e010efafcef687e`](https://github.com/MrMybal/CyUI/tree/e8ccec0a96ed820fc46e86059e010efafcef687e). Recompiler ChatUI après un changement des structures publiques de CyUI.

```powershell
$uiSource = (Resolve-Path ../CyUI).Path
$mcpSource = (Resolve-Path ../CyMCPSDK).Path
$coreSource = (Resolve-Path ../CyToolsCore).Path
$mcpPrefix = "$PWD/build/cymcp-install"
$corePrefix = "$PWD/build/cytools-install"
$mcpRevision = git -C $mcpSource rev-parse HEAD
$release = @('-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded')

cmake -S $mcpSource -B build/cymcp-native @release `
  -DCYMCP_BUILD_CHAT_UI=ON "-DCYMCP_CYUI_SOURCE_DIR=$uiSource" `
  -DCYMCP_BUILD_TESTS=OFF -DCYMCP_BUILD_EXAMPLES=OFF -DCYMCP_BUILD_LOCAL=OFF
cmake --build build/cymcp-native
cmake --install build/cymcp-native --prefix $mcpPrefix

cmake -S "$coreSource/Native" -B build/cytools-native @release `
  "-DCMAKE_PREFIX_PATH=$mcpPrefix" "-DCYTOOLS_CYMCP_REVISION=$mcpRevision"
cmake --build build/cytools-native
cmake --install build/cytools-native --prefix $corePrefix

cmake -S . -B build/standalone @release `
  -DCYBINARYLAB_BUILD_APP=ON `
  "-DCYBINARYLAB_UI_CYUI_SOURCE_DIR=$uiSource" `
  "-DCYBINARYLAB_APP_CYTOOLS_SOURCE_DIR=$coreSource" `
  "-DCMAKE_PREFIX_PATH=$corePrefix;$mcpPrefix" `
  "-DSDL3_DIR=C:/SDK/SDL3/lib/cmake/SDL3"
cmake --build build/standalone
ctest --test-dir build/standalone --output-on-failure
cmake --install build/standalone --prefix out/standalone
```

Remplacer `SDL3_DIR` par le chemin du paquet SDL, ou utiliser `CYBINARYLAB_APP_SDL_SOURCE_DIR` pour compiler SDL avec le même runtime. Pour les vues d’exécutables et de désassemblage, activer `CYBINARYLAB_WITH_LIEF` et `CYBINARYLAB_WITH_CAPSTONE` et fournir les deux SDK. Pour compiler sans chat, utiliser `-DCYBINARYLAB_APP_WITH_CHAT=OFF` et le SDK natif peut être construit avec `-DCYMCP_BUILD_CHAT_UI=OFF -DCYMCP_BUILD_AI=OFF`.

L’installation Windows inclut la DLL de communication dans `bin/` et les licences natives dans `LICENCES/`. `cybinarylab-mcp --version` indique les versions réellement chargées. Les schémas de requête et de job proviennent du dépôt CyToolsCore fourni à la compilation. L’hôte natif exécute les analyses C++ dans des tâches temporaires en mémoire. La communication locale utilise le SDK natif sans runtime Python à l’exécution. Le moteur et les panneaux réutilisables peuvent toujours être compilés indépendamment de l’application.

## Utiliser l’application

Lancer `CyBinaryLab` ou `CyBinaryLab.exe` dans `bin/`. Ouvrir un fichier avec **Fichier → Ouvrir un fichier**, `Ctrl+O`, la liste des fichiers récents de l’écran d’accueil ou un glisser-déposer. **Fichier → Comparer avec un fichier** (`Ctrl+Maj+O`) choisit la seconde source de la page **Comparaison**. On peut aussi fournir les deux chemins au lancement.

La fenêtre se compose d’une barre d’outils (ouvrir, comparer, aller à l’offset, rechercher, **Analyse complète**), d’une barre latérale avec le fichier ouvert et les pages d’analyse, de la page courante, de l’inspecteur de sélection et d’une barre d’état (analyse en cours, sélection, offset survolé, taille). À l’ouverture, CyBinaryLab identifie le format et calcule le SHA‑256 des fichiers de 512 Mio au plus. **Analyse complète** (`F5`) enchaîne l’empreinte, la recherche de fichiers intégrés, les chaînes et l’entropie, puis l’inspection de l’exécutable ; la page **Vue d’ensemble** résume ensuite les constats.

La page **Dossier** tient le numéro de dossier, l’analyste, des notes, les signets (`Ctrl+B` sur une sélection) et la chronologie de tout ce qui a été fait ; **Exporter le rapport…** produit un rapport HTML autonome, imprimable en PDF. Chaque dossier est enregistré à chaque modification dans le sous-dossier `cases` du dossier de préférences, jamais à côté de la preuve. La page **Règles** applique des règles YARA (sous-ensemble natif), **Volumes** lit les partitions MBR/GPT et les volumes FAT, et les artefacts ZIP ou PDF s’ouvrent pour en extraire le contenu. Le catalogue PRONOM est copié dans `bin/pronom`.

Les analyses tournent en arrière-plan, l’une après l’autre. `Échap` ou **Annuler** arrête l’analyse en cours et vide la file. Les plans de bits et le carving fragmenté se règlent directement dans leurs pages. Les fichiers validés, les reconstructions et la sélection s’exportent avec **Exporter…** ou `Ctrl+E`. **Affichage** permet d’afficher l’inspecteur et de choisir la langue et le thème ; ces choix et les fichiers récents sont conservés dans `settings.ini` du dossier de préférences.

Le manuel hors ligne s’ouvre avec **Aide → Manuel utilisateur** ou **F1**, dans la langue de l’interface. Son fichier se trouve dans `bin/Documentation/Documentation.html` après installation.

## Installer et mettre à jour avec CyInstaller

Sous Windows x64, exécuter le setup hors ligne de CyBinaryLab. Choisir un dossier vide pour la première installation, par exemple `%LOCALAPPDATA%\Programs\CyBinaryLab`. Les réglages, dossiers d’analyse et conversations restent dans `%LOCALAPPDATA%\CyLabs\CyBinaryLab`. Une désinstallation standard les conserve. Les fichiers de preuve restent à leur emplacement d’origine.

Dans une installation gérée, **Aide → Rechercher des mises à jour…** ouvre la fenêtre CyInstaller. Après accord, elle demande la fermeture normale de CyBinaryLab, applique la mise à jour et rouvre les preuves de la session. L’application confirme son premier affichage après la relance. Si CyInstaller signale des échecs répétés de démarrage, sa fenêtre propose le retour arrière. En cas de moteur ou d’enregistrement absent, utiliser un setup de confiance pour installer ou réparer l’application.

Le dépôt de distribution actuel est privé. Distribuer le setup hors ligne par un canal de confiance. CyInstaller peut chercher des mises à jour en ligne lorsque `source.github` désigne des releases signées accessibles sans authentification. Activer `CYBINARYLAB_INSTALLER_AUTO_CHECK` à la compilation dans ce cas. Ce réglage respecte le canal et l’intervalle gérés par CyInstaller.

### Produire le setup hors ligne

Compiler l’application en Release avec la procédure ci-dessus. Utiliser le CLI et l’interface issus de la même compilation de CyInstaller 0.1.0. Le manifeste `.cyinstaller/cyinstaller.json` contient l’identifiant permanent et la clé publique. Garder le fichier `publisher.key` correspondant hors du dépôt et du paquet.

```powershell
./.cyinstaller/Build-Release.ps1 -BuildDirectory build/standalone `
  -CyInstallerSource ../CyInstaller -OutputDirectory out/cyinstaller-0.5.0
```

Le script utilise par défaut la clé privée du profil Windows sous `CyInstaller/PublisherKeys/CyBinaryLab` dans `%LOCALAPPDATA%`. Fournir `-SigningKey` si elle se trouve ailleurs. Pour la version suivante, mettre à jour la version CMake et `CHANGELOG.md`, puis ajouter `-PreviousUpdate out/cyinstaller-0.5.0/update.json`. Conserver ensemble le setup, les archives, le manifeste signé et les sommes de contrôle de la release.

## Poser une question dans le chat intégré

Ouvrir le fichier à analyser puis sélectionner **Chat IA**. Dans **Connexion au modèle**, choisir un fournisseur, vérifier l’URL et renseigner le modèle et, si nécessaire, la clé API. Choisir **Connecter**, puis poser une question telle que « Quels sont les premiers octets de `e1` et quel format indiquent-ils ? ».

Le panneau propose Ollama, les serveurs compatibles OpenAI Chat Completions, OpenAI, Anthropic et OpenRouter. Avec Ollama local, le champ modèle peut rester vide pour sélectionner un modèle installé. Choisir un modèle qui accepte les appels d’outils. Le service choisi reçoit la conversation et les résultats d’outils nécessaires à la réponse. La clé API et l’URL de connexion restent en mémoire pendant la session de CyBinaryLab.

Le chat utilise le catalogue d’analyse CyToolsCore en lecture seule. `e1` désigne le fichier principal et `e2` la comparaison, lorsqu’elle est ouverte. Les outils travaillent sur les sources déjà ouvertes dans la fenêtre. Le chat conserve les noms et arguments d’outils déjà enregistrés dans les conversations. L’activité du panneau montre les appels à mesure qu’ils sont exécutés.

### Reprendre une conversation

Le chat sauvegarde automatiquement les messages et les résultats MCP au fil des échanges. Sous Windows, l’historique est dans `%LOCALAPPDATA%\CyLabs\CyBinaryLab\chat`. Sur les autres plateformes, il se trouve dans le sous-dossier `chat` du répertoire de préférences de l’application.

Rouvrir le fichier et afficher **Chat IA**. Une fois la recherche d’historique terminée, le panneau sélectionne la dernière conversation enregistrée. La liste **Conversation** permet d’en choisir une autre ou de créer une **Nouvelle conversation**. Pour reprendre, vérifier l’URL, saisir de nouveau la clé API si nécessaire et cliquer sur **Reprendre la conversation**. CyBinaryLab réutilise le fournisseur et le modèle de la conversation.

L’historique est lié au chemin normalisé et au SHA‑256 du fichier principal et, le cas échéant, du fichier de comparaison. Un changement de fichier termine la conversation active. Une preuve modifiée ou une comparaison différente possède son propre historique.

## Connecter un client IA via MCP

Dans l’application, ouvrir les preuves voulues et choisir **MCP → Copier la configuration client**. Ajouter l’entrée `cybinarylab` à la configuration stdio du client. Celui-ci lance le serveur compagnon en utilisant les fichiers indiqués dans les arguments `--file`.

```json
{
  "mcpServers": {
    "cybinarylab": {
      "command": "D:/Outils/CyBinaryLab/bin/cybinarylab-mcp.exe",
      "args": ["--file", "D:/Preuves/image.bin", "--file", "D:/Preuves/comparaison.bin"]
    }
  }
}
```

Les fichiers sont ouverts en lecture seule au démarrage du serveur. Le serveur tourne dans un processus distinct de la fenêtre et communique en stdio. Pour modifier les fichiers accessibles, mettre à jour les arguments `--file` dans la configuration du client et relancer le serveur. Les opérations d’import, d’export de fichiers et de partage de tâches sont désactivées. Le client reçoit ses résultats JSON dans la réponse.

Le protocole MCP externe suit maintenant le contrat CyToolsCore. Appeler `op_list_evidence` avec `{"parameters":{}}` pour lancer l’inventaire. Pour lire deux octets, appeler `op_read_bytes` avec `{"parameters":{"evidence":"e1","offset":0,"length":2}}`. Chaque envoi retourne un job dans `structuredContent.result`. Interroger `cy_get_job` avec son `jobId` et lire `outputs` lorsque `state` vaut `Completed`. En cas d’échec, consulter `error`. `cy_cancel_job` demande l’annulation. `cy_finish_task` libère les jobs du lot. La fermeture de la connexion libère ses tâches temporaires.

`cy_can_run` vérifie les arguments et le choix du backend avant l’envoi. Les jobs utilisent le backend `native`, la priorité `Normal` et des délais de file et d’exécution plafonnés à 300 secondes. Le suivi passe par `cy_get_job`.

| Outil MCP | Résultat |
|---|---|
| `op_ai_communication_status` | Versions natives, transport et catalogue effectif avec `includeOperations` |
| `op_list_evidence` | Identifiants, tailles et état des backends LIEF et Capstone |
| `op_read_bytes`, `op_sha256_range` | Octets bruts en hexadécimal ou empreinte de la plage demandée |
| `op_scan_signatures`, `op_search_hex`, `op_triage` | Signatures, plages de carving, motifs à jokers, entropie et chaînes ASCII |
| `op_compare` | Hunks d’un diff entre deux plages autorisées |
| `op_inspect_executable` | Aperçu des sections, imports et symboles avec LIEF |
| `op_disassemble_section` | Page d’instructions d’une section exécutable avec Capstone et LIEF |

Les fenêtres de scan, de recherche et de comparaison sont bornées à 16 Mio. Les outils de parcours indiquent la plage analysée et l’offset suivant lorsqu’il reste des octets. L’inspection d’exécutable accepte une image complète de 32 Mio maximum. Les adresses virtuelles sont sérialisées en hexadécimal pour conserver leur précision sur 64 bits.
