---
id: analysis
title: Analyser et comparer des fichiers
description: Lancer l’analyse complète, examiner des plages, interpréter les signatures et récupérer des fragments de fichiers.
section: Guide
parent: overview
order: 10
previous: quickstart
next: case
sourceRevision: 4
---

Commencez par le fichier entier, puis réduisez la portée lorsqu’un constat demande un examen précis. Conservez la source, l’offset et la longueur avec chaque observation. [Le tutoriel de première analyse](doc:quickstart) présente le parcours complet jusqu’au rapport.

## Lancer l’analyse complète {#summary}

Appuyez sur **F5** ou choisissez **Analyse complète**. CyBinaryLab calcule les empreintes manquantes du fichier entier, lit au besoin la table de partitions, recherche les fichiers intégrés, extrait les chaînes, mesure l’entropie et, si la compilation inclut LIEF, inspecte l’exécutable. Il compare aussi les fichiers lorsqu’une seconde source est ouverte. La **Vue d’ensemble** réunit ensuite les résultats :

- **Identification** liste les formats reconnus au début du fichier et signale une extension qui ne correspond pas au contenu.
- **Preuve** donne la taille et le SHA-256, avec **Copier** pour le consigner.
- **Analyses** indique les analyses déjà lancées, avec **Lancer** ou **Ouvrir** pour chacune.
- **Constats principaux** résume les artefacts validés, les données à forte entropie, les URL et chemins trouvés dans les chaînes, les détails de l’exécutable et les différences.
- **Profil d’entropie** montre tout le fichier ; cliquez dessus pour afficher ces octets.

Lorsqu’une analyse propose **Portée**, choisissez **Sélection** pour examiner uniquement les octets sélectionnés, par exemple une partition d’une image disque. Choisissez le fichier entier pour revenir à une analyse complète. L’identification initiale, la lecture de la table de partitions et les empreintes mises en file par **Analyse complète** portent toujours sur la preuve entière.

## Inspecter les octets {#hex}

La **Vue hexadécimale** fait défiler tout le fichier. Cliquez sur un octet, faites glisser pour sélectionner une plage ou maintenez **Maj** pour étendre la sélection ; utilisez le clavier pour déplacer le curseur. Le champ d’offset du widget accepte l’hexadécimal. Appuyez sur **Ctrl+G** pour saisir un offset hexadécimal ou un offset décimal précédé de `#`, puis sur **Entrée**.

Pour rechercher des octets, choisissez **Hexa**, **Texte** ou **UTF-16** et saisissez le motif, par exemple `50 4B ?? ?4`. `??` accepte n’importe quel octet, et chaque quartet peut être un joker, comme dans `?4` ou `4?`. Passez d’une correspondance à l’autre avec **F3** et **Maj+F3**. Les correspondances, les artefacts détectés et les différences sont surlignés dans les octets et repérés le long de la barre de défilement. **Actions de sélection** permet de rechercher la sélection, de l’analyser, d’y poser un signet ou de l’exporter. Faites un clic droit sur les octets pour les copier en hexadécimal ou en ASCII.

L’**inspecteur** décode les octets au début de la sélection en entiers de 8 à 64 bits, flottants, binaire, heure Unix, date DOS, FILETIME et GUID, dans l’ordre des octets choisi. Cliquez sur une valeur pour la copier. Il décode aussi la sélection en texte ASCII, UTF-8 ou UTF-16 et indique la section d’exécutable, l’artefact ou le champ de structure qui la contient. Notez la source et l’offset lorsque vous signalez une correspondance.

## Identifier et comparer {#identify}

**Artefacts** liste les signatures de fichiers trouvées dans toute la preuve. Le statut **Structure validée** signifie que les octets forment un fichier PNG, BMP, WAV ou ZIP complet ; **Signature seule** est une piste à confirmer. **Structure** montre les champs des artefacts validés. Cliquez sur une ligne : ses octets apparaissent dans le volet hexadécimal sous la liste, sans quitter la page.

**Chaînes** liste le texte ASCII lisible avec son type (URL, chemin, e-mail, clé de registre, module) ; filtrez-le et augmentez la longueur minimale pour réduire le bruit. **Entropie** trace l’entropie par fenêtre et liste les régions au-dessus de 7,5 bits par octet. Une entropie élevée peut venir de la compression ou du chiffrement : croisez-la avec le format et la structure.

Choisissez **Contenu** à côté d’un ZIP validé pour lister ses membres, puis **Extraire…** pour en enregistrer un : CyBinaryLab le décompresse et vérifie son CRC. Dans les compilations avec qpdf, **Pièces jointes** à côté d’un PDF liste ses fichiers intégrés.

## Comparer deux fichiers {#compare}

1. Ouvrez la preuve principale, puis choisissez **Fichier → Comparer avec un fichier** (**Ctrl+Maj+O**) pour ouvrir la seconde source.
2. Ouvrez **Comparaison**, vérifiez les deux noms de fichiers et la **Portée**, puis choisissez **Comparer les fichiers**. **Analyse complète** met aussi cette comparaison en file lorsque la seconde source est présente.
3. Sélectionnez une différence pour afficher les octets des deux côtés. La liste distingue remplacements, insertions et suppressions ; les offsets peuvent différer après réalignement.

**Résultat attendu :** la page liste les plages modifiées ou indique que les plages comparées sont identiques. Consignez les deux sources et leurs offsets respectifs. Si la comparaison est absente, [vérifiez la seconde source et l’état de l’analyse](doc:troubleshooting#comparison).

## Récupérer et inspecter {#recover}

Dans **Carving**, saisissez l’offset de départ et la longueur de la zone, ou choisissez **Utiliser la sélection**, puis la taille de bloc du support. Le premier bloc doit commencer par un en-tête PNG, ZIP, BMP ou WAV. **Reconstruire le fichier** essaie les agencements des blocs suivants et liste chaque fichier reconstruit avec son SHA-256 et les plages physiques d’origine.

Dans **Plans de bits**, choisissez un canal et un bit d’un fichier PNG, BMP ou WAV puis **Analyser le plan de bits**. La page explique chaque statistique ; comparez les mesures inhabituelles avec une référence adaptée.

**Exécutable → Indicateurs** liste des pistes à examiner : sections inscriptibles et exécutables, code compressé, noms de packers, point d’entrée hors du code, peu d’imports et imports regroupés par capacité, comme l’injection de processus ou le réseau. Des logiciels légitimes en déclenchent aussi certaines.

Les compilations avec LIEF listent les sections, imports, symboles et bibliothèques des fichiers PE, ELF et Mach-O dans **Exécutable**. Avec LIEF et Capstone, **Désassemblage** décode aussi une section de code, avec offsets de fichier et adresses virtuelles ; choisissez **Désassembler** à côté d’une section de code pour l’y ouvrir.

## Appliquer des règles YARA {#rules}

**Règles** s’ouvre sur des règles d’exemple. Modifiez-les, ou choisissez **Charger des règles…** pour ouvrir un fichier `.yar`, puis **Appliquer les règles**. Les correspondances listent chaque règle avec les chaînes trouvées ; cliquez-en une pour afficher ses octets. CyBinaryLab implémente le sous-ensemble courant de YARA : chaînes texte avec `nocase`, `wide`, `ascii` et `fullword`, chaînes hexadécimales avec jokers et sauts bornés, `#a`, `$a at`, `$a in`, `any|all|N of`, `filesize`, `uint8/16/32` et références à des règles précédentes. Les expressions régulières, les modules et les boucles `for` sont signalés comme erreurs avec leur numéro de ligne, jamais ignorés.

## Parcourir une image disque {#volumes}

L’ouverture d’un fichier lit sa table de partitions. **Volumes** liste les partitions MBR ou GPT avec leur type, leur début et leur taille ; **Ouvrir les fichiers** lit une partition FAT12, FAT16 ou FAT32. Pour l’image d’un volume seul, choisissez **Lire un système de fichiers FAT**. La liste des fichiers comprend les entrées supprimées : filtrez-la, affichez **Supprimés uniquement**, cliquez sur un fichier pour voir ses octets et **Exportez**-le. Un fichier supprimé est récupéré à partir de clusters contigus : vérifiez son contenu. NTFS, exFAT et ext4 ne sont pas encore lus.

## Exporter une preuve {#export}

Choisissez **Exporter…** à côté d’un artefact validé ou d’un fichier reconstruit, ou appuyez sur **Ctrl+E** pour exporter la sélection. CyBinaryLab écrit les octets exacts dans le fichier choisi et ne modifie jamais la preuve. Pour un fichier reconstruit, consignez avec l’export le SHA-256 affiché dans **Carving**.

## Relier un constat à ses octets {#workflow}

Le graphe relie les tâches principales. Sélectionnez un nœud pour lire son rôle et ouvrir son guide. Utilisez **Explorer le graphe** pour déplacer et zoomer ; **Échap** quitte l’exploration. **Vue textuelle : nœuds et connexions** présente les mêmes relations sous forme de liste avec recherche. L’agrandissement du graphe reste dans la fenêtre du manuel.

```graph
{"id":"investigation-flow","title":"D’une piste à un constat documenté","nodes":[{"id":"identify","title":"Identifier et analyser","description":"Reconnaître le format et lancer les analyses. Une signature reste une piste tant que sa structure n’est pas vérifiée.","x":0,"y":0,"outputs":[{"id":"next","label":"Constat","type":"exec"}],"link":"doc:analysis#summary"},{"id":"inspect","title":"Inspecter les octets","description":"Vérifier la structure, l’offset d’origine et la longueur. Une forte entropie ne suffit pas à établir un chiffrement.","x":310,"y":0,"inputs":[{"id":"in","label":"Piste","type":"exec"}],"outputs":[{"id":"save","label":"Consigner","type":"exec"},{"id":"extract","label":"Extraire","type":"exec"}],"link":"doc:analysis#hex"},{"id":"export","title":"Exporter un artefact","description":"Enregistrer le contenu validé ou les octets sélectionnés, en conservant l’origine et les plages de reconstruction éventuelles.","x":620,"y":180,"inputs":[{"id":"in","label":"Octets","type":"exec"}],"outputs":[{"id":"next","label":"Consigner","type":"exec"}],"link":"doc:analysis#export"},{"id":"case","title":"Documenter le dossier","description":"Poser un signet sur la plage, expliquer le constat et exporter un rapport des analyses effectivement exécutées.","x":930,"y":0,"inputs":[{"id":"in","label":"Constat","type":"exec"}],"link":"doc:case#report"}],"links":[{"from":["identify","next"],"to":["inspect","in"]},{"from":["inspect","save"],"to":["case","in"]},{"from":["inspect","extract"],"to":["export","in"]},{"from":["export","next"],"to":["case","in"]}]}
```
