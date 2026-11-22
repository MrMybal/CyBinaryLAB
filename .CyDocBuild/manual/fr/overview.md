---
id: overview
title: Premiers pas avec CyBinaryLab
description: Ouvrir un fichier de preuve et choisir un espace de travail.
section: Guide
order: 0
sourceRevision: 1
---

## Ouvrir un fichier {#open-a-file}

Lancez CyBinaryLab et choisissez **Fichier → Ouvrir un fichier**, appuyez sur **Ctrl+O** ou déposez un fichier sur la fenêtre. L’application ouvre les preuves en lecture. Utilisez l’espace Fichiers pour afficher les octets, sélectionner une plage et lancer une analyse. Choisissez **Aide → Manuel utilisateur** ou appuyez sur **F1** pour revenir à ce guide.

Choisissez **Fichier → Comparer avec un fichier** pour ouvrir une seconde source. L’exécutable autonome accepte également le fichier principal et le fichier de comparaison facultatif comme arguments. Le menu **Affichage** permet de choisir la langue et le thème de l’espace de travail.

## Choisir une analyse {#choose-an-analysis}

- [Inspecter les octets, comparer les fichiers et récupérer des artefacts](doc:analysis#hex).
- [Poser des questions sur les preuves ouvertes et reprendre une conversation](doc:chat#connect).
- [Connecter un client MCP externe](doc:mcp#configuration).
- [Intégrer le moteur C++20 ou les panneaux CyUI](doc:library#build).

## Essayer un échantillon {#try-a-sample}

Le dépôt source contient `tests/corpus`. Commencez par `formats/extension_changee.txt` et inspectez ses premiers octets pour identifier son format réel. Les dossiers `documents` et `messages` contiennent de courts exemples en français pour la comparaison et des exercices de chiffrement historique. Consultez le dossier source `corriges` après l’exercice.
