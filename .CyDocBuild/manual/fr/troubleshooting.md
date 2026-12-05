---
id: troubleshooting
title: Résoudre un problème
description: Vérifier la portée, les entrées et les outils disponibles, puis confirmer la réussite de la tâche.
section: Aide
order: 50
previous: library
next:
sourceRevision: 3
---

Choisissez le symptôme ci-dessous. Si vous hésitez sur l’outil à utiliser, revenez à [la présentation des tâches](doc:overview#choose-an-analysis). Conservez le message d’erreur exact lorsqu’une vérification ne résout pas le problème.

## Une analyse ou une empreinte manque {#analysis}

**Vérification :** regardez dans la barre d’état si une tâche s’exécute ou attend, puis vérifiez la **Portée**. Les empreintes initiales sont automatiques uniquement pour les fichiers de 512 Mio au plus. Une liste de constats vide diffère d’une analyse qui n’a pas été exécutée.

**Action :** attendez la fin de la file ou lancez **F5** pour obtenir les empreintes du fichier entier et les analyses nécessaires. Si vous avez arrêté la file avec **Échap**, relancez l’analyse voulue. Pour un examen local, sélectionnez les octets visés et choisissez **Sélection** dans la portée de l’analyse ; utilisez le fichier entier pour une analyse complète.

**Résultat attendu :** la barre d’état redevient inactive et la page concernée présente les résultats terminés ou un résultat vide. Les empreintes mises en file par **Analyse complète** portent sur le fichier entier, même si d’autres analyses utilisent une sélection. Consultez [la portée des analyses](doc:analysis#summary).

## Un offset ouvre le mauvais emplacement {#offsets}

**Vérification :** le champ du widget hexadécimal utilise l’hexadécimal ; **Ctrl+G** accepte aussi le décimal avec le préfixe `#`. Par exemple, l’hexadécimal `100` et le décimal `#256` désignent le même octet.

**Action :** utilisez **Ctrl+G**, saisissez la base voulue et vérifiez l’offset dans l’inspecteur. Après une comparaison ou une reconstruction de fragments, distinguez les offsets de chaque source des offsets logiques reconstruits.

**Résultat attendu :** les octets sélectionnés et l’inspecteur correspondent à la plage que vous souhaitiez examiner. Consultez [l’inspection des octets](doc:analysis#hex).

## Un outil est indisponible ou une signature non validée {#backends}

| Symptôme | Vérification et remède | Résultat attendu |
|---|---|---|
| L’inspection d’exécutable ou le désassemblage est indisponible | Utilisez une compilation avec LIEF pour inspecter PE/ELF/Mach-O et LIEF plus Capstone pour désassembler. Choisissez une section de code d’un exécutable inspecté. | Les sections de l’exécutable apparaissent et **Désassembler** peut décoder une section prise en charge. |
| Les pièces jointes PDF ou coefficients JPEG sont indisponibles | Ils nécessitent respectivement le backend optionnel qpdf ou JPEG. Utilisez une compilation avec le backend requis. | L’action correspondante est disponible pour une entrée prise en charge. |
| Un artefact indique **Signature seule** | La validation structurelle native couvre PNG, BMP, WAV et ZIP/ZIP64. Les autres signatures, données tronquées ou structures endommagées demandent un examen complémentaire. | Vous distinguez une signature candidate d’un artefact complet validé. |
| Une règle YARA échoue avec un numéro de ligne | Lisez la ligne signalée ; expressions régulières, modules et boucles `for` dépassent le sous-ensemble natif. Adaptez la règle à [la syntaxe prise en charge](doc:analysis#rules). | La règle s’exécute ou signale une erreur de syntaxe restante précise. |
| Une image disque n’a pas de liste de fichiers | Lisez ses partitions, puis ouvrez un volume FAT12/16/32. Pour l’image d’un volume FAT seul, choisissez **Lire un système de fichiers FAT**. NTFS, exFAT et ext4 ne sont pas pris en charge. | Un volume FAT pris en charge liste les fichiers ; les entrées supprimées demandent encore une vérification du contenu. |

Pour une compilation personnalisée, consultez [les backends optionnels](doc:library#optional). Une forte entropie et les indicateurs d’exécutable sont des pistes à examiner, plutôt que des conclusions sur un chiffrement ou un comportement malveillant.

## La comparaison est vide ou indisponible {#comparison}

**Vérification :** vérifiez les deux noms de fichiers dans **Comparaison** et si l’analyse a été exécutée. Ouvrir le second fichier ne produit pas à lui seul un résultat de comparaison.

**Action :** choisissez le second fichier voulu, réglez la **Portée**, puis choisissez **Comparer les fichiers**. Modifier ou fermer la seconde source invalide la comparaison précédente. Après une insertion ou une suppression, lisez séparément l’offset de chaque côté.

**Résultat attendu :** les plages modifiées apparaissent ou la page indique explicitement que les plages comparées sont identiques. Suivez [les étapes de comparaison](doc:analysis#compare).

## Un rapport ou un dossier est incomplet {#report}

**Vérification :** confirmez le nom du fichier de preuve, les analyses terminées et la liste des signets du dossier. Un rapport inclut les résultats déjà disponibles ; il ne lance pas les analyses manquantes.

**Action :** terminez les analyses nécessaires, enregistrez les modifications de signet avec **Enregistrer le signet**, puis exportez un nouveau rapport dans un dossier accessible en écriture. Rouvrez la même preuve pour retrouver son dossier dans les préférences de l’application, et non dans le dossier de la preuve.

**Résultat attendu :** le HTML enregistré affiche l’identité de la preuve, les empreintes, les constats et les notes attendus. Consultez [les informations du dossier et l’export du rapport](doc:case).

## Le chat ne se connecte pas ou ne retrouve pas une conversation {#chat}

**Vérification :** contrôlez le fournisseur, l’URL, le modèle et la clé API. Un service Ollama local doit être démarré et le modèle choisi doit accepter les appels d’outils. Les paramètres de connexion doivent être renseignés de nouveau après le redémarrage de l’application.

**Action :** ouvrez d’abord la preuve, corrigez les paramètres et choisissez **Connecter** ou **Reprendre la conversation**. Attendez la recherche d’historique. Pour reprendre un échange antérieur, rouvrez les mêmes chemins normalisés et les contenus inchangés des fichiers principal et de comparaison.

**Résultat attendu :** la conversation s’ouvre et l’activité des outils concerne les bons fichiers `e1` et, s’il est présent, `e2`. Un fichier ou une comparaison modifiés possède un historique distinct. Consultez [la connexion et l’historique du chat](doc:chat).

## Un client MCP externe ne démarre pas le serveur {#mcp}

**Vérification :** confirmez que la configuration copiée vise l’exécutable `cybinarylab-mcp` installé et que chaque chemin `--file` existe. Conservez la bibliothèque de communication distribuée à côté de l’exécutable.

**Action :** recopiez **MCP → Copier la configuration client** après avoir ouvert les preuves voulues, actualisez la configuration du client et redémarrez son serveur stdio. Utilisez `cybinarylab-mcp --version` pour vérifier le chargement de l’exécutable ; conservez son erreur exacte s’il échoue.

**Résultat attendu :** `operations.list_evidence` annonce les sources autorisées. Si une opération renvoie un `jobId`, récupérez son résultat avec `jobs.get_job` plutôt que de considérer la réponse initiale comme la sortie finale. Consultez [le parcours MCP](doc:mcp#jobs).

## Le manuel est vide ou les notes de lecture disparaissent {#reader}

**Lecteur vide :** extrayez ou copiez le dossier `Documentation/` complet. Ouvrez `Documentation.html` avec `DocData/` à côté. Copier le HTML seul ne suffit pas. Rouvrez-le dans un navigateur récent ; aucun serveur web n’est nécessaire.

**Sujet introuvable :** revenez à la présentation et utilisez l’arbre ou la recherche. Effacez les filtres au besoin. Signalez le lien d’aide exact si un bouton ouvre toujours un sujet absent.

**Notes de lecture absentes :** ouvrez le même manuel dans le même navigateur et choisissez **Mon espace**. Les règles de stockage du navigateur peuvent empêcher la conservation ; lorsque le stockage est indisponible, exportez les favoris et notes avant de fermer la session temporaire. L’export JSON en conserve une copie ; cette version du lecteur ne propose pas d’import. Ces notes sont distinctes des dossiers de l’application.

**Résultat attendu :** le lecteur affiche la navigation et le texte ; les notes disponibles apparaissent dans **Mon espace** et peuvent être exportées. Si un schéma ou graphe est illisible à la taille courante, agrandissez-le dans le lecteur ou utilisez son explication textuelle. **Échap** ferme l’agrandissement.

## Conserver les détails utiles pour l’assistance {#support}

Notez la version de l’application, le système, l’action, la portée et le message d’erreur exact. Pour un problème de manuel, notez aussi l’adresse de la page et la version du navigateur. Pour un problème de backend, indiquez les backends optionnels présents dans la compilation. Relisez noms de fichiers, captures et extraits d’analyse avant de transmettre des informations liées aux preuves par votre canal d’assistance habituel.


## Une mise à jour ne s’installe pas {#updates}

**Release privée / HTTP 404 :** connectez-vous à GitHub et téléchargez manuellement l’installateur hors ligne ou le ZIP portable complet. L’updater embarqué ne s’authentifie pas aux assets privés.

**Retour de confiance / Ed25519 :** les mises à jour ordinaires refusent volontairement le passage au mode GitHub. Suivez la [migration conservant les données](doc:overview#updates).

**Empreinte incorrecte :** supprimez le téléchargement altéré ou incomplet et récupérez une copie neuve de la même release. Ne désactivez jamais la vérification.

**Chemin portable hors de la copie :** utilisez un dossier accessible en écriture dont `UserData` et `_cyinstall` ne pointent pas ailleurs. Sauvegardez vos données avant de les transférer dans une extraction neuve.

**Mise à jour DEB nécessitant une élévation :** autorisez APT à installer le paquet local vérifié avec les droits administrateur. Conservez le format de paquet installé ; aucun dépôt APT éditeur n’est nécessaire.
