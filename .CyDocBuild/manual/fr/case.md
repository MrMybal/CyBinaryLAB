---
id: case
title: Tenir un dossier et exporter un rapport
description: Poser des signets sur des plages d’octets, prendre des notes, suivre la chronologie et partager un rapport HTML.
section: Guide
parent: overview
order: 15
sourceRevision: 1
---

## Informations du dossier {#details}

Ouvrez la page **Dossier**. Saisissez le **Numéro de dossier**, l’**Analyste** et des **Notes** : CyBinaryLab les enregistre dès que vous quittez le champ. **Ouvert le** indique la première ouverture de la preuve dans ce dossier.

Chaque fichier de preuve a son propre dossier, conservé dans le sous-dossier `cases` des préférences de l’application (`%LOCALAPPDATA%/CyLabs/CyBinaryLab/cases` sous Windows). CyBinaryLab n’écrit jamais à côté de la preuve. Rouvrir le même fichier restaure son dossier.

## Signets {#bookmarks}

Sélectionnez des octets puis appuyez sur **Ctrl+B**, choisissez **Signet** dans l’inspecteur, ou faites un clic droit sur la sélection dans une vue hexadécimale et choisissez **Ajouter un signet**. Les signets apparaissent en vert dans la vue hexadécimale, et dans l’inspecteur quand le curseur s’y trouve.

Dans **Dossier → Signets**, cliquez sur un signet pour afficher ses octets, modifiez son **Libellé** et sa **Note** puis choisissez **Enregistrer le signet**. **Supprimer** le retire.

## Chronologie {#timeline}

**Dossier → Chronologie** liste, du plus récent au plus ancien, tout ce qui a été fait sur la preuve : ouverture, empreintes, chaque analyse terminée avec son résultat, signets, exports avec le SHA-256 du fichier exporté, et rapports. La chronologie est enregistrée automatiquement.

## Exporter le rapport {#report}

Choisissez **Exporter le rapport…** dans la page **Dossier** ou le menu **Fichier**. Le rapport HTML contient les informations du dossier, l’identité et les empreintes de la preuve (MD5, SHA-1, SHA-256), le format identifié et les candidats PRONOM, les constats de chaque analyse lancée, les signets avec un extrait hexadécimal et toute la chronologie. Il est rédigé dans la langue de l’interface, ne dépend d’aucun autre fichier et s’imprime en PDF depuis n’importe quel navigateur.
