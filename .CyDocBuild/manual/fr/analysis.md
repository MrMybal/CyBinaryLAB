---
id: analysis
title: Analyser et comparer des fichiers
description: Lancer l’analyse complète, examiner des plages, interpréter les signatures et récupérer des fragments de fichiers.
section: Guide
parent: overview
order: 10
sourceRevision: 2
---

## Lancer l’analyse complète {#summary}

Appuyez sur **F5** ou choisissez **Analyse complète**. CyBinaryLab calcule le SHA-256, recherche les fichiers intégrés, extrait les chaînes, mesure l’entropie et, si la compilation inclut LIEF, inspecte l’exécutable. La **Vue d’ensemble** réunit ensuite les résultats :

- **Identification** liste les formats reconnus au début du fichier et signale une extension qui ne correspond pas au contenu.
- **Preuve** donne la taille et le SHA-256, avec **Copier** pour le consigner.
- **Analyses** indique les analyses déjà lancées, avec **Lancer** ou **Ouvrir** pour chacune.
- **Constats principaux** résume les artefacts validés, les données à forte entropie, les URL et chemins trouvés dans les chaînes, les détails de l’exécutable et les différences.
- **Profil d’entropie** montre tout le fichier ; cliquez dessus pour afficher ces octets.

Chaque page d’analyse possède un sélecteur **Portée**. Choisissez **Sélection** pour limiter les analyses aux octets sélectionnés dans la vue hexadécimale, par exemple une partition d’une image disque.

## Inspecter les octets {#hex}

La **Vue hexadécimale** fait défiler tout le fichier. Cliquez sur un octet, faites glisser pour sélectionner une plage ou maintenez **Maj** pour étendre la sélection ; les flèches, **Page préc.**, **Page suiv.**, **Début** et **Fin** déplacent le curseur. Saisissez un offset dans le champ de la barre, en hexadécimal ou en décimal après `#`, puis appuyez sur **Entrée**.

Pour rechercher des octets, choisissez **Hexa**, **Texte** ou **UTF-16** et saisissez le motif, par exemple `50 4B ?? ?4`. `??` accepte n’importe quel octet, et chaque quartet peut être un joker, comme dans `?4` ou `4?`. Passez d’une correspondance à l’autre avec **F3** et **Maj+F3**. Les correspondances, les artefacts détectés et les différences sont surlignés dans les octets et repérés le long de la barre de défilement. Un clic droit sur la sélection permet de la copier, de la rechercher, d’y limiter les analyses ou de l’exporter.

L’**inspecteur** décode les octets au début de la sélection en entiers de 8 à 64 bits, flottants, binaire, heure Unix, date DOS, FILETIME et GUID, dans l’ordre des octets choisi. Cliquez sur une valeur pour la copier. Il décode aussi la sélection en texte ASCII, UTF-8 ou UTF-16 et indique la section d’exécutable, l’artefact ou le champ de structure qui la contient. Notez la source et l’offset lorsque vous signalez une correspondance.

## Identifier et comparer {#identify}

**Artefacts** liste les signatures de fichiers trouvées dans toute la preuve. Le statut **Structure validée** signifie que les octets forment un fichier PNG, BMP, WAV ou ZIP complet ; **Signature seule** est une piste à confirmer. **Structure** montre les champs des artefacts validés. Cliquez sur une ligne : ses octets apparaissent dans le volet hexadécimal sous la liste, sans quitter la page.

**Chaînes** liste le texte ASCII lisible avec son type (URL, chemin, e-mail, clé de registre, module) ; filtrez-le et augmentez la longueur minimale pour réduire le bruit. **Entropie** trace l’entropie par fenêtre et liste les régions au-dessus de 7,5 bits par octet. Une entropie élevée peut venir de la compression ou du chiffrement : croisez-la avec le format et la structure.

Avec deux sources ouvertes, **Comparaison** liste les remplacements, insertions et suppressions, et affiche côte à côte les octets de la différence choisie. Tenez compte des offsets dans les deux sources lorsque vous signalez une modification.

## Récupérer et inspecter {#recover}

Dans **Carving**, saisissez l’offset de départ et la longueur de la zone, ou choisissez **Utiliser la sélection**, puis la taille de bloc du support. Le premier bloc doit commencer par un en-tête PNG, ZIP, BMP ou WAV. **Reconstruire le fichier** essaie les agencements des blocs suivants et liste chaque fichier reconstruit avec son SHA-256 et les plages physiques d’origine.

Dans **Plans de bits**, choisissez un canal et un bit d’un fichier PNG, BMP ou WAV puis **Analyser le plan de bits**. La page explique chaque statistique ; comparez les mesures inhabituelles avec une référence adaptée.

Les compilations avec LIEF listent les sections, imports, symboles et bibliothèques des fichiers PE, ELF et Mach-O dans **Exécutable**. Avec LIEF et Capstone, **Désassemblage** décode aussi une section de code, avec offsets de fichier et adresses virtuelles ; choisissez **Désassembler** à côté d’une section de code pour l’y ouvrir.

## Exporter une preuve {#export}

Choisissez **Exporter…** à côté d’un artefact validé ou d’un fichier reconstruit, ou appuyez sur **Ctrl+E** pour exporter la sélection. CyBinaryLab écrit les octets exacts dans le fichier choisi et ne modifie jamais la preuve. Pour un fichier reconstruit, consignez avec l’export le SHA-256 affiché dans **Carving**.
