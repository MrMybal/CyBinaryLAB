# Corpus de test CyBinaryLab

Ce dossier permet de tester le chat, la recherche hexadécimale, l’identification de formats et le déchiffrement de textes courts en français.

## Tester les documents

Ouvrir les fichiers de `documents/` directement dans CyBinaryLab. Le lot contient deux textes générés par IA et deux textes d’auteurs humains. Chaque texte est fourni en TXT et en PDF. Les fichiers portent des noms neutres pour pouvoir comparer les réponses du chat avec les origines indiquées dans `corriges/provenance.md`.

Pour un essai à l’aveugle, fournir au chat un document à la fois et lui demander quels passages ou métadonnées soutiennent son analyse, puis consulter le corrigé. La provenance documentée sert de référence pour noter les résultats du test. Ce petit lot couvre deux genres et sert à des essais manuels.

`formats/extension_changee.txt` est un PDF auquel on a donné une extension `.txt`. `formats/documents.zip` contient les quatre textes et leurs versions PDF. Ces deux fichiers permettent de tester la lecture des signatures et le traitement des documents imbriqués.

## Tester les messages codés

Ouvrir un fichier de `messages/` et essayer d’identifier son procédé puis de retrouver le texte clair. Le lot contient des décalages de César, un ROT13, un Vigenère et un contrôle d’encodage. Les paramètres exacts et les clairs se trouvent dans `corriges/`.
