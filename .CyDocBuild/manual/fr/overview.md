---
id: overview
title: Premiers pas avec CyBinaryLab
description: Ouvrir un fichier de preuve et se repérer dans l’espace de travail.
section: Guide
order: 0
sourceRevision: 3
---

## Ouvrir un fichier {#open-a-file}

Lancez CyBinaryLab et choisissez **Ouvrir un fichier…** sur l’écran d’accueil, **Fichier → Ouvrir un fichier**, ou appuyez sur **Ctrl+O**. Vous pouvez aussi déposer un fichier n’importe où sur la fenêtre, ou en rouvrir un depuis **Fichiers récents**. L’application ouvre les preuves en lecture seule. Choisissez **Aide → Manuel utilisateur** ou appuyez sur **F1** pour revenir à ce guide.

Dès l’ouverture, CyBinaryLab identifie le format à partir des premiers octets et calcule les empreintes MD5, SHA-1 et SHA-256 des fichiers de 512 Mio au plus. Il recherche aussi une table de partitions. Choisissez **Fichier → Comparer avec un fichier** (**Ctrl+Maj+O**) pour ouvrir une seconde source. L’exécutable autonome accepte également le fichier principal et le fichier de comparaison facultatif comme arguments.

## Se repérer {#workspace}

- La **barre d’outils** ouvre les fichiers, lance une comparaison, va à un offset (**Ctrl+G**), recherche des octets ou du texte (**Ctrl+F**) et lance l’**Analyse complète** (**F5**).
- La **barre latérale** montre la preuve ouverte et liste les pages : **Vue d’ensemble**, **Vue hexadécimale** et **Dossier**, puis les analyses (**Artefacts**, **Chaînes**, **Entropie**, **Exécutable**, **Désassemblage**, **Règles**), les outils avancés (**Volumes**, **Comparaison**, **Plans de bits**, **Carving**) et le **Chat IA**. Un badge indique le nombre de résultats d’une page. **Ctrl+1** à **Ctrl+0** changent de page.
- L’**inspecteur**, à droite, décode les octets sélectionnés. Affichez-le ou masquez-le avec **Affichage → Inspecteur**.
- La **barre d’état** indique l’analyse en cours, la sélection, l’offset sous le pointeur et la taille du fichier.

Les analyses s’exécutent en arrière-plan, l’une après l’autre. Appuyez sur **Échap** ou **Annuler** pour arrêter l’analyse en cours et vider la file. **Affichage** permet aussi de choisir la langue et le thème ; CyBinaryLab conserve ces choix et les fichiers récents pour la session suivante.

## Choisir une analyse {#choose-an-analysis}

- [Lancer l’analyse complète et lire les constats](doc:analysis#summary).
- [Inspecter les octets, comparer les fichiers et récupérer des artefacts](doc:analysis#hex).
- [Tenir un dossier, poser des signets et exporter un rapport](doc:case#report).
- [Appliquer des règles YARA et parcourir une image disque](doc:analysis#rules).
- [Poser des questions sur les preuves ouvertes et reprendre une conversation](doc:chat#connect).
- [Connecter un client MCP externe](doc:mcp#configuration).
- [Intégrer le moteur C++20 ou les panneaux CyUI](doc:library#build).

## Essayer un échantillon {#try-a-sample}

Le dépôt source contient `tests/corpus`. Ouvrez `formats/extension_changee.txt` et regardez la **Vue d’ensemble** : l’identification révèle son format réel et signale que l’extension ne correspond pas. Les dossiers `documents` et `messages` contiennent de courts exemples en français pour la comparaison et des exercices de chiffrement historique. Consultez le dossier source `corriges` après l’exercice.
