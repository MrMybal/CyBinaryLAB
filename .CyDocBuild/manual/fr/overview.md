---
id: overview
title: Découvrir CyBinaryLab
description: Identifier les fichiers, inspecter leurs octets et consigner les constats dans un dossier.
section: Guide
order: 0
previous:
next: quickstart
sourceRevision: 8
---

CyBinaryLab est un espace de travail de bureau et une bibliothèque C++20 pour l’analyse forensique de fichiers et de flux binaires. Partez des octets d’un fichier pour identifier son format, inspecter le contenu intégré et le comparer à une autre source. L’application ouvre les preuves en lecture seule ; vous choisissez où enregistrer les fichiers extraits et les rapports.

Pour une première investigation, suivez [votre première analyse de fichier](doc:quickstart). Pour une tâche précise, consultez [le guide d’analyse](doc:analysis) ou [le dépannage](doc:troubleshooting). Les développeurs peuvent accéder directement à [l’intégration de la bibliothèque et des panneaux](doc:library).

## Ouvrir un fichier {#open-a-file}

Lancez CyBinaryLab et choisissez **Ouvrir un fichier…** sur l’écran d’accueil, **Fichier → Ouvrir un fichier**, ou appuyez sur **Ctrl+O**. Vous pouvez aussi déposer un fichier n’importe où sur la fenêtre, ou en rouvrir un depuis **Fichiers récents**. L’application ouvre les preuves en lecture seule. Choisissez **Aide → Manuel utilisateur** ou appuyez sur **F1** pour revenir à ce guide.

Dès l’ouverture, CyBinaryLab identifie le format à partir des premiers octets et calcule les empreintes MD5, SHA-1 et SHA-256 des fichiers de 512 Mio au plus. Il recherche aussi une table de partitions. Choisissez **Fichier → Comparer avec un fichier** (**Ctrl+Maj+O**) pour ouvrir une seconde source. L’exécutable autonome accepte également le fichier principal et le fichier de comparaison facultatif comme arguments.

## Se repérer {#workspace}

Avant de parcourir les outils, choisissez comment lancer l’application :

- **Copie installée :** lancez le `*-setup.exe` Windows ou le `*-setup.run` Linux reçu. Sous Linux, rendez le setup exécutable avec `chmod +x`. Les données de l’application restent dans votre profil. Sous Ubuntu 24.04+, installez le DEB avec `sudo apt install ./CyBinaryLab-0.5.2-linux-x64.deb`. Il réside dans `/opt/mrmybal.cybinarylab` et conserve les données par utilisateur. Choisissez RUN ou DEB et gardez ce format.
- **Copie portable :** extrayez tout le `*-portable.zip` dans son propre dossier accessible en écriture, puis lancez `bin/CyBinaryLab.exe` sous Windows ou `bin/CyBinaryLab` sous Linux. Les réglages vont dans `UserData/config/settings.ini`, les dossiers d’enquête et conversations dans `UserData/data/cases` et `UserData/data/chat`. Conservez tout le dossier lorsque vous le déplacez. Les preuves restent à leurs chemins d’origine.

Les installateurs Windows EXE et Linux RUN proposent un dossier nommé **CyBinaryLab** : `%LOCALAPPDATA%/Programs/CyBinaryLab` sous Windows et `~/.local/opt/CyBinaryLab` sous Linux. Vous pouvez choisir une autre destination accessible en écriture dans le setup ; Program Files n’est pas imposé. Le DEB conserve son emplacement système géré par APT ; choisissez RUN pour personnaliser le dossier Linux.

Changer une valeur par défaut ne déplace aucune installation existante. Gardez son dossier actuel pour les mises à jour. Pour déplacer une copie installée, fermez-la, sauvegardez réglages/dossiers/conversations hors du programme, désinstallez **en conservant les données**, vérifiez que la nouvelle cible est disponible, puis réinstallez à cet endroit. Ne renommez pas un dossier installé et ne modifiez pas ses reçus/registre. Si une cible neuve est occupée, identifiez ses fichiers et utilisez la procédure de désinstallation existante avant de relancer le setup ; n’ajoutez pas de suffixe d’installateur. Les dossiers portables complets gardent leur déplacement pris en charge.

**Aide → Rechercher des mises à jour…** ouvre CyInstaller sur les deux plateformes. Une copie portable contient aussi **CyInstallerUpdate** à sa racine. La disponibilité des mises à jour dépend de l’accès à la source des releases. Utilisez un setup hors ligne ou une nouvelle archive portable si cette source est indisponible, et sauvegardez `UserData/` avant de remplacer manuellement une copie portable.

- La **barre d’outils** ouvre les fichiers, lance une comparaison, va à un offset (**Ctrl+G**), recherche des octets ou du texte (**Ctrl+F**) et lance l’**Analyse complète** (**F5**).
- La **barre latérale** montre la preuve ouverte et liste les pages : **Vue d’ensemble**, **Vue hexadécimale** et **Dossier**, puis les analyses (**Artefacts**, **Chaînes**, **Entropie**, **Exécutable**, **Désassemblage**, **Règles**), les outils avancés (**Volumes**, **Comparaison**, **Plans de bits**, **Carving**) et le **Chat IA**. Un badge indique le nombre de résultats d’une page. **Ctrl+1** à **Ctrl+0** changent de page.
- L’**inspecteur**, à droite, décode les octets sélectionnés. Affichez-le ou masquez-le avec **Affichage → Inspecteur**.
- La **barre d’état** indique l’analyse en cours, la sélection, l’offset sous le pointeur et la taille du fichier.

Les analyses s’exécutent en arrière-plan, l’une après l’autre. Appuyez sur **Échap** ou **Annuler** pour arrêter l’analyse en cours et vider la file. **Affichage** permet aussi de choisir la langue et le thème ; CyBinaryLab conserve ces choix et les fichiers récents pour la session suivante.

## Choisir une tâche {#choose-an-analysis}

- [Lancer l’analyse complète et lire les constats](doc:analysis#summary).
- [Inspecter des plages d’octets précises](doc:analysis#hex), [comparer deux fichiers](doc:analysis#compare) ou [récupérer des fragments](doc:analysis#recover).
- [Tenir un dossier, poser des signets et exporter un rapport](doc:case#report).
- [Appliquer des règles YARA](doc:analysis#rules) ou [parcourir une image disque](doc:analysis#volumes).
- [Poser des questions sur les preuves ouvertes et reprendre une conversation](doc:chat#connect).
- [Connecter un client MCP externe](doc:mcp#configuration).
- [Intégrer le moteur C++20 ou les panneaux CyUI](doc:library#build).

## Installer les mises à jour et migrer les anciennes versions {#updates}

La version 0.5.2 utilise explicitement la **confiance GitHub** : HTTPS et empreintes SHA-256, sans signature cryptographique de release. Récupérez le paquet et `SHA256SUMS.txt` depuis la [release 0.5.2](https://github.com/MrMybal/CyBinaryLAB/releases/tag/v0.5.2). Windows : `Get-FileHash <fichier> -Algorithm SHA256`. Linux : `sha256sum -c SHA256SUMS.txt` à côté des fichiers téléchargés (les assets absents sont signalés séparément).

Le dépôt de distribution est public. Téléchargez les installateurs hors ligne ou archives portables et utilisez **Aide → Rechercher des mises à jour…** sans authentification GitHub. Les recherches automatiques restent désactivées dans ces binaires inchangés. Si une recherche échoue, conservez son erreur exacte ; cet échec ne signifie pas que votre version est à jour.

**Les installations Ed25519 existantes, dont la 0.5.0, refusent une mise à jour ordinaire vers le mode GitHub.** Ne modifiez pas leur état de confiance pour contourner cette protection. Utilisez cette migration explicite :

1. Fermez CyBinaryLab et sauvegardez `%LOCALAPPDATA%/CyLabs/CyBinaryLab` sous Windows, ou `$XDG_DATA_HOME/CyLabs/CyBinaryLab` sous Linux (défaut `~/.local/share/CyLabs/CyBinaryLab`). Ces dossiers contiennent réglages, dossiers d’enquête et conversations ; sauvegardez les preuves séparément.
2. Pour une copie installée, utilisez son désinstalleur **sans effacer les données utilisateur**, puis lancez le nouvel installateur hors ligne pour une installation neuve. Gardez les mêmes chemins de données. L’identité reste `mrmybal.cybinarylab`.
3. Pour une copie portable, sauvegardez `UserData/`, extrayez le nouveau `*-portable.zip` complet dans un dossier vide distinct, puis copiez uniquement `UserData/` dans cette copie. Lancez son `bin/CyBinaryLab` ; gardez l’ancienne copie jusqu’à vérification des réglages, dossiers et conversations.
4. Rouvrez les mêmes chemins de preuve et vérifiez que les dossiers et conversations sont présents.

Les mises à jour suivantes dans le même mode de confiance utilisent le moteur `_cyinstall` de cette copie, conservent les données et peuvent proposer un retour arrière si une version précédente est disponible. Une installation DEB délègue à APT l’installation du DEB local vérifié ; la modification du paquet demande les droits administrateur. Aucun dépôt APT éditeur n’est ajouté. Les archives complètes `*-portable.zip` sont destinées aux utilisateurs ; les fichiers `*-portable-payload.zip` servent à l’updater.

## Essayer un échantillon {#try-a-sample}

Le dépôt source contient `tests/corpus`. Ouvrez `formats/extension_changee.txt` et regardez la **Vue d’ensemble** : elle identifie un contenu PDF malgré l’extension `.txt`. [Le tutoriel de première analyse](doc:quickstart#investigate) vous accompagne sur cet échantillon. Les dossiers `documents` et `messages` contiennent de courts exemples en français pour la comparaison et des exercices de chiffrement historique. Consultez le dossier source `corriges` après l’exercice. Ces échantillons appartiennent au dépôt source et peuvent être absents d’une application installée.

## Lire et parcourir ce manuel {#manual}

Utilisez l’arbre des pages pour les sujets, le sommaire de la page pour ses rubriques et **Précédent / Suivant** pour le parcours conseillé. Recherchez dans le champ du haut ou appuyez sur **Ctrl+K** ; un résultat peut ouvrir directement la rubrique correspondante. Effacez les filtres de contenu ou de langage du code si la recherche semble trop restreinte.

Le sélecteur de langue conserve le même sujet en anglais ou en français. **Mon espace**, dans l’en-tête, conserve les favoris et notes privées du manuel dans ce navigateur. Ces notes de lecture sont distinctes des [signets de preuve du dossier](doc:case#bookmarks). Consultez [le dépannage du lecteur](doc:troubleshooting#reader) si le manuel ou les notes enregistrées ne s’affichent pas.
