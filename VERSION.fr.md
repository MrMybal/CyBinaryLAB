# CyBinaryLab 0.5.2

[English](VERSION.md)

Changements de la version 0.5.2 :

- Moteur CyInstaller actualisé, confiance GitHub explicite (HTTPS et SHA-256, sans signature cryptographique de release).
- Installateurs Windows EXE, Linux RUN et DEB, et ZIP portables complets pour les deux plateformes.
- Migration manuelle des installations Ed25519 ; la distribution publique permet les téléchargements et recherches manuelles sans authentification.
- Contrôle des limites des chemins portables, identité et données stables, aide bilingue hors ligne actualisée.

- Intégration de HexView de CyUI 1.3.0, avec actions de sélection et commandes de comparaison cohérentes.
- Lecteur hors ligne CyDoc 0.2.0, première investigation guidée, dépannage et parcours complets en anglais/français avec liens stables.
- Préparation des distributions Windows et Linux x64 avec installateurs hors ligne et versions portables.

Fonctions conservées dans cette version :

- Bibliothèque C++20 pour les signatures, le carving, la reconstruction de fragments, l’inspection hexadécimale, PRONOM et le désassemblage optionnel.
- Panneaux CyUI réutilisables et application autonome séparée avec historique du chat par preuve et serveur MCP CyToolsCore 0.14.1.
- Manuel hors ligne en anglais et en français, accessible depuis l’application.
- Empreintes MD5/SHA-1/SHA-256, tables de partitions MBR/GPT, volumes FAT avec fichiers supprimés, règles YARA (sous-ensemble natif), indicateurs d’exécutables et cibles de fuzzing.
- Espace de travail repensé : vue hexadécimale continue, inspecteur, pages guidées, dossier d’enquête avec signets, chronologie et rapport HTML.

Recompilez les clients de la version 0.4 avec les en-têtes 0.5. Les structures d’analyse indiquent le caractère exécutable des sections et l’ordre des octets des instructions. Les clients MCP externes envoient des jobs `op_*` et lisent les résultats avec `cy_get_job`.

La version 0.5.2 a été compilée et testée sous Windows x64 et Ubuntu 24.04 x64 dans WSL2. Les deux builds incluent LIEF 1.0.0 et Capstone 5.0.7 ; les backends qpdf et coefficients JPEG restent optionnels et ne sont pas activés dans ces paquets. Linux nécessite glibc 2.39 ou plus récent, libcurl et un bureau X11 ou Wayland. Le [guide de l’application autonome](app/README.md) détaille les prérequis.
