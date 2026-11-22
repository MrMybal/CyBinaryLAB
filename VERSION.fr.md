# CyBinaryLab 0.5.0

[English](VERSION.md)

- Bibliothèque C++20 pour les signatures, le carving, la reconstruction de fragments, l’inspection hexadécimale, PRONOM et le désassemblage optionnel.
- Panneaux CyUI réutilisables et application autonome séparée avec historique du chat par preuve et serveur MCP CyToolsCore 0.14.1.
- Manuel hors ligne en anglais et en français, accessible depuis l’application.

Recompilez les clients de la version 0.4 avec les en-têtes 0.5. Les structures d’analyse indiquent le caractère exécutable des sections et l’ordre des octets des instructions. Les clients MCP externes envoient des jobs `op_*` et lisent les résultats avec `cy_get_job`.

Le build actuel de l’application a été vérifié sous Windows x64. Les analyseurs optionnels sont disponibles lorsque leurs dépendances sont intégrées à la compilation. Le [guide de l’application autonome](app/README.md) détaille les prérequis.
