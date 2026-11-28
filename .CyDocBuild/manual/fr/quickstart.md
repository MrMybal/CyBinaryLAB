---
id: quickstart
title: Votre première analyse de fichier
description: Identifier un fichier déguisé, inspecter sa signature et consigner un constat dans un rapport HTML.
section: Guide
parent: overview
order: 5
previous: overview
next: analysis
sourceRevision: 1
---

À la fin de ce tutoriel, vous aurez identifié un fichier dont l’extension est trompeuse, posé un signet sur son en-tête et exporté un rapport. Aucun modèle IA ni backend d’analyse optionnel n’est nécessaire.

## Préparer un échantillon {#prepare}

Prévoyez l’application de bureau et un dossier accessible en écriture pour votre rapport. Dans le dépôt source, utilisez `tests/corpus/formats/extension_changee.txt`. C’est un PDF portant une extension `.txt`. Si vous disposez seulement de l’application installée, copiez un petit PDF et remplacez l’extension de la copie par `.txt`.

Conservez le fichier d’origine pendant tout l’exercice. L’application le lit ; le dossier d’analyse et le rapport sont enregistrés séparément.

```diagram
{"type":"flow","title":"Votre première investigation","description":"Ouvrir l’échantillon, inspecter ses octets, puis conserver le constat dans un rapport de dossier.","nodes":[{"id":"open","label":"Ouvrir et identifier","x":20,"y":20,"width":180,"link":"doc:quickstart#investigate"},{"id":"inspect","label":"Inspecter et annoter","x":270,"y":20,"width":180,"link":"doc:quickstart#record"},{"id":"report","label":"Exporter le rapport","x":520,"y":20,"width":180,"link":"doc:case#report"}],"edges":[{"from":"open","to":"inspect"},{"from":"inspect","to":"report"}]}
```

## Identifier et inspecter {#investigate}

```steps
{"items":[{"title":"Ouvrir l’échantillon","body":"Appuyez sur **Ctrl+O** et choisissez l’échantillon `.txt`. Attendez la fin des tâches initiales, puis ouvrez la **Vue d’ensemble**.","result":"L’identification reconnaît un contenu PDF et signale une incohérence d’extension. La taille et les empreintes sont visibles pour ce petit échantillon.","troubleshooting":"Si le format diffère, vérifiez que vous avez choisi le bon échantillon. Pour une empreinte absente ou une tâche inachevée, consultez [le dépannage des analyses](doc:troubleshooting#analysis)."},{"title":"Inspecter la signature","body":"Ouvrez la **Vue hexadécimale**, appuyez sur **Ctrl+G** et allez à l’offset `0`. Sélectionnez les cinq premiers octets.","result":"Les octets sont `25 50 44 46 2D`, soit `%PDF-` en ASCII. Les octets suivants donnent la version du PDF. L’inspecteur indique l’offset sélectionné et la longueur.","troubleshooting":"Si les octets diffèrent, revenez à la **Vue d’ensemble** et vérifiez le nom du fichier ouvert. Consultez [la saisie des offsets](doc:troubleshooting#offsets) si vous arrivez au mauvais endroit."},{"title":"Lancer l’analyse complète","body":"Choisissez la portée du fichier entier et appuyez sur **F5**. Attendez la fin de la file, puis ouvrez **Artefacts** et sélectionnez le résultat PDF.","result":"Sélectionner le résultat de signature affiche ses octets. **Signature seule** est attendu pour le PDF : la validation native de fichiers complets couvre d’autres formats. **Chaînes** et **Entropie** affichent aussi leurs résultats.","troubleshooting":"Si aucun résultat n’apparaît, vérifiez la portée sélectionnée et attendez la fin de la file. Consultez [les limites de validation et des backends](doc:troubleshooting#backends) avant d’interpréter une signature comme un fichier récupéré complet."}]}
```

Une incohérence d’extension indique que le nom du fichier contredit son contenu. Elle ne prouve pas une intention malveillante. Une signature désigne un format candidat ; la validation de sa structure apporte un élément plus solide.

## Consigner et partager le constat {#record}

```steps
{"items":[{"title":"Poser un signet sur l’en-tête","body":"Sélectionnez à nouveau les cinq premiers octets et appuyez sur **Ctrl+B**. Dans **Dossier → Signets**, sélectionnez le signet, donnez-lui le libellé `En-tête PDF`, ajoutez une note expliquant l’incohérence d’extension et choisissez **Enregistrer le signet**.","result":"Le dossier liste le signet à l’offset `0`, de longueur `5`, avec votre note.","troubleshooting":"Si le signet est indisponible, vérifiez qu’une plage d’octets est sélectionnée. [Le guide du dossier](doc:case#bookmarks) décrit les autres points d’entrée."},{"title":"Exporter et lire le rapport","body":"Renseignez les informations du dossier, puis choisissez **Exporter le rapport…** et enregistrez-le dans le dossier prévu. Ouvrez le HTML enregistré dans un navigateur.","result":"Le rapport contient le nom de la preuve, les empreintes, les constats d’analyse et la note du signet. Il s’ouvre comme fichier autonome.","troubleshooting":"S’il manque un résultat, terminez l’analyse correspondante et exportez un nouveau rapport. Consultez [le dépannage des rapports](doc:troubleshooting#report)."}]}
```

Poursuivez avec [l’analyse et la comparaison](doc:analysis), [la gestion du dossier](doc:case) ou [le chat IA](doc:chat). Pour comparer deux versions d’un document, ouvrez le second fichier et suivez [Comparer deux fichiers](doc:analysis#compare).
