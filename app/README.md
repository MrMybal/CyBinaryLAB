# CyBinaryLab autonome

Le dépôt fournit trois points d’intégration.

| Besoin | Cible CMake |
|---|---|
| Moteur C++20 | `CyBinaryLab::CyBinaryLab` |
| Panneaux à intégrer dans une application CyUI | `CyBinaryLab::UI` dans `ui/` |
| Application native et serveur MCP local | `CyBinaryLabApp` et `CyBinaryLabMcp` dans `app/` |

## Compiler l’application

Activer `CYBINARYLAB_BUILD_APP` avec CMake 3.24 ou plus récent. Fournir **CyUI 1.3.0**, SDL 3.4 ou plus récent et le paquet natif **CyToolsCommunication 0.14.1** de CyToolsCore. Le SDK natif embarqué par CyToolsCore gère le transport MCP. Le chat utilise le composant fournisseur et panneau `ChatUI` de ce même CyMCPSDK. Si l’hôte fournit déjà CyUI, activer `HexView` et, lorsque `CYBINARYLAB_APP_WITH_CHAT` est actif, `DocumentViews` dans `CYUI_MODULES`.

Voici une compilation depuis des dépôts locaux. Utiliser le même compilateur et le même réglage de runtime sur Windows. L’exemple utilise Release et `MultiThreaded` pour permettre l’ajout du SDK LIEF statique officiel. La compilation a été vérifiée avec CyToolsCommunication 0.14.1 (CyToolsCore `f135ab2505e396dd08d744d6f9307124d154d46b`) et CyMCPSDK 0.7.3 (`34b423a2bb6f3fa80b0b10309eb452cd80aa181e`). Faire pointer `$coreSource` et `$mcpSource` vers ces sources ou vers des révisions compatibles avec CyToolsCommunication 0.14.1.

Compiler ChatUI et CyBinaryLab avec la même copie des sources CyUI au commit [`1e9ed1f5fb6981fb54644184766c44a3cb93691e`](https://github.com/MrMybal/CyUI/tree/1e9ed1f5fb6981fb54644184766c44a3cb93691e). L’exemple extrait ce commit dans `build/` à partir d’un clone local du dépôt officiel. Recompiler ChatUI lors du changement de version.

```powershell
$uiCheckout = (Resolve-Path ../CyUI).Path
$uiRevision = '1e9ed1f5fb6981fb54644184766c44a3cb93691e'
$uiSource = "$PWD/build/cyui-1.3.0"
$uiArchive = "$uiSource.tar"
New-Item -ItemType Directory -Force $uiSource | Out-Null
git -C $uiCheckout archive --format=tar "--output=$uiArchive" $uiRevision
if ($LASTEXITCODE -ne 0) { throw 'Impossible d’archiver la révision CyUI requise.' }
tar -xf $uiArchive -C $uiSource
if ($LASTEXITCODE -ne 0) { throw 'Impossible d’extraire les sources CyUI.' }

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

Sous Linux, utiliser les mêmes options CMake pour les chemins de sources et de paquets. Compiler CyMCPSDK avec `-DCMAKE_POSITION_INDEPENDENT_CODE=ON` pour l’utiliser avec la bibliothèque partagée CyToolsCommunication. Prévoir les en-têtes de libcurl et les dépendances de développement SDL3 pour le backend de bureau choisi. L’installation place `libcytools_communication.so` à côté des deux exécutables dans `bin/`.

## Utiliser l’application

Lancer `CyBinaryLab` ou `CyBinaryLab.exe` dans `bin/`. Ouvrir un fichier avec **Fichier → Ouvrir un fichier**, `Ctrl+O`, la liste des fichiers récents de l’écran d’accueil ou un glisser-déposer. **Fichier → Comparer avec un fichier** (`Ctrl+Maj+O`) choisit la seconde source de la page **Comparaison**. On peut aussi fournir les deux chemins au lancement.

La vue **Hexadécimal** affiche les octets avec CyUI HexView. Le champ du widget accepte les offsets hexadécimaux. `Ctrl+G` ouvre la saisie hexadécimale ou décimale avec le préfixe `#`. **Actions de sélection** permet de rechercher les octets sélectionnés, de restreindre l’analyse à la sélection, de créer un signet ou d’exporter la plage. Le clic droit sur les octets propose la copie en hexadécimal ou en ASCII.

La fenêtre se compose d’une barre d’outils (ouvrir, comparer, aller à l’offset, rechercher, **Analyse complète**), d’une barre latérale avec le fichier ouvert et les pages d’analyse, de la page courante, de l’inspecteur de sélection et d’une barre d’état (analyse en cours, sélection, offset survolé, taille). À l’ouverture, CyBinaryLab identifie le format et calcule le SHA‑256 des fichiers de 512 Mio au plus. **Analyse complète** (`F5`) enchaîne l’empreinte, la recherche de fichiers intégrés, les chaînes et l’entropie, puis l’inspection de l’exécutable ; la page **Vue d’ensemble** résume ensuite les constats.

La page **Dossier** tient le numéro de dossier, l’analyste, des notes, les signets (`Ctrl+B` sur une sélection) et la chronologie de tout ce qui a été fait ; **Exporter le rapport…** produit un rapport HTML autonome, imprimable en PDF. Chaque dossier est enregistré à chaque modification dans le sous-dossier `cases` du dossier de préférences, jamais à côté de la preuve. La page **Règles** applique des règles YARA (sous-ensemble natif), **Volumes** lit les partitions MBR/GPT et les volumes FAT, et les artefacts ZIP ou PDF s’ouvrent pour en extraire le contenu. Le catalogue PRONOM est copié dans `bin/pronom`.

Les analyses tournent en arrière-plan, l’une après l’autre. `Échap` ou **Annuler** arrête l’analyse en cours et vide la file. Les plans de bits et le carving fragmenté se règlent directement dans leurs pages. Les fichiers validés, les reconstructions et la sélection s’exportent avec **Exporter…** ou `Ctrl+E`. **Affichage** permet d’afficher l’inspecteur et de choisir la langue et le thème ; ces choix et les fichiers récents sont conservés dans `settings.ini` du dossier de préférences.

Le [manuel hors ligne](../Documentation/Documentation.html#/fr/overview) s’ouvre avec **Aide → Manuel utilisateur** ou **F1**, dans la langue de l’interface. Son fichier se trouve dans `bin/Documentation/Documentation.html` après installation. Le lecteur CyDoc 0.2.0 propose un [tutoriel de première analyse](../Documentation/Documentation.html#/fr/quickstart), les [guides d’analyse](../Documentation/Documentation.html#/fr/analysis) et le [dépannage](../Documentation/Documentation.html#/fr/troubleshooting), avec une édition anglaise complète. Distribuer le dossier `Documentation/` entier, y compris `DocData/`. Les sources et la génération restent dans [.CyDocBuild/](../.CyDocBuild/README.md).

## Installer et mettre à jour avec CyInstaller

Sous Windows x64, exécuter le setup hors ligne de CyBinaryLab. Choisir un dossier vide pour la première installation, par exemple `%LOCALAPPDATA%\Programs\CyBinaryLab`. Les réglages, dossiers d’analyse et conversations restent dans `%LOCALAPPDATA%\CyLabs\CyBinaryLab`. Une désinstallation standard les conserve. Les fichiers de preuve restent à leur emplacement d’origine.

Les installateurs Windows EXE et Linux RUN proposent un dossier nommé **CyBinaryLab** : `%LOCALAPPDATA%/Programs/CyBinaryLab` sous Windows et `~/.local/opt/CyBinaryLab` sous Linux. Vous pouvez choisir une autre destination accessible en écriture dans le setup ; Program Files n’est pas imposé. Le DEB conserve son emplacement système géré par APT ; choisissez RUN pour personnaliser le dossier Linux.

Changer une valeur par défaut ne déplace aucune installation existante. Gardez son dossier actuel pour les mises à jour. Pour déplacer une copie installée, fermez-la, sauvegardez réglages/dossiers/conversations hors du programme, désinstallez **en conservant les données**, vérifiez que la nouvelle cible est disponible, puis réinstallez à cet endroit. Ne renommez pas un dossier installé et ne modifiez pas ses reçus/registre. Si une cible neuve est occupée, identifiez ses fichiers et utilisez la procédure de désinstallation existante avant de relancer le setup ; n’ajoutez pas de suffixe d’installateur. Les dossiers portables complets gardent leur déplacement pris en charge.

Dans une installation gérée Windows ou Linux, **Aide → Rechercher des mises à jour…** ouvre la fenêtre CyInstaller. Après accord, elle demande la fermeture normale de CyBinaryLab, applique la mise à jour et rouvre les preuves de la session. L’application confirme son premier affichage après la relance. Si CyInstaller signale des échecs répétés de démarrage, sa fenêtre propose le retour arrière. En cas de moteur ou d’enregistrement absent, utiliser un setup de confiance pour installer ou réparer l’application.

La release 0.5.2 emploie explicitement la confiance GitHub (`signing.mode: "github"`), HTTPS et SHA-256, sans clé ni signature cryptographique de release. Le dépôt de distribution est public : le menu peut rechercher manuellement les mises à jour sans authentification GitHub. Les binaires existants conservent `CYBINARYLAB_INSTALLER_AUTO_CHECK` désactivé et n’embarquent aucun jeton.

Sous Linux x64, le setup RUN propose `~/.local/opt/CyBinaryLab`. Le DEB s’installe avec `sudo apt install ./CyBinaryLab-0.5.2-linux-x64.deb` dans `/opt/mrmybal.cybinarylab`. Choisir un format et le conserver. L’updater d’un DEB délègue à APT l’installation du fichier local vérifié, sans dépôt APT éditeur. Les données restent dans `$XDG_DATA_HOME/CyLabs/CyBinaryLab` (défaut `~/.local/share/CyLabs/CyBinaryLab`).

**Migration depuis la 0.5.0 / Ed25519 :** une mise à jour ordinaire refuse le retour au mode GitHub. Fermer, sauvegarder les données, désinstaller sans les effacer, puis installer le nouveau setup à neuf. Pour un portable, extraire le ZIP complet dans un dossier distinct puis transférer seulement `UserData/`. Voir le [parcours détaillé](../Documentation/Documentation.html#/fr/overview/updates). Ne pas modifier l’état de confiance existant pour contourner son contrôle.

### Produire les distributions hors ligne

Utiliser les CLI et interfaces correspondantes de la dernière release publiée CyInstaller 0.1.0, après vérification du SHA-256 GitHub et de son `SHA256SUMS.txt`. Le [guide de release](../.cyinstaller/README.md) décrit les commandes Windows/Linux et la réunion des métadonnées. Le manifeste commun conserve `mrmybal.cybinarylab`, déclare les dossiers portables et produit EXE, RUN, DEB et ZIP. Aucun paramètre de clé ni GitHub Actions n’est nécessaire.

### Utiliser la version portable

Extraire tout `CyBinaryLab-0.5.2-win-x64-portable.zip` ou `CyBinaryLab-0.5.2-linux-x64-portable.zip` dans un dossier accessible en écriture. Lancer `bin/CyBinaryLab.exe` ou `bin/CyBinaryLab`. Les réglages sont dans `UserData/config/settings.ini`, les dossiers dans `UserData/data/cases` et les conversations dans `UserData/data/chat`. Le dossier entier peut être déplacé. Les chemins des preuves restent ceux d’origine ; déplacer les preuves peut changer l’identité de leurs dossiers et conversations.

Le lanceur `CyInstallerUpdate` à la racine et le menu Aide utilisent le moteur local, sans enregistrer la copie comme installation système. Sauvegarder `UserData/` avant un remplacement manuel. La désinstallation d’une copie portable consiste à supprimer son dossier après sauvegarde des données voulues.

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
