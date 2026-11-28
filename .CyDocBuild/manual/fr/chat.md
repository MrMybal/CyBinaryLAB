---
id: chat
title: Analyser avec le chat IA
description: Connecter un modèle et reprendre les conversations locales par preuve.
section: Guide
parent: overview
order: 20
previous: case
next: mcp
sourceRevision: 4
---

## Connecter un modèle {#connect}

Ouvrez un fichier de preuve et sélectionnez **Chat IA** en bas de la barre latérale. Choisissez un fournisseur, vérifiez l’URL, renseignez le modèle et indiquez une clé API si nécessaire, puis choisissez **Connecter**. Pour une instance Ollama locale, vous pouvez laisser le modèle vide afin que le chat choisisse un modèle installé. Sélectionnez un modèle qui prend en charge les appels d’outils.

Posez une question comme « Quels sont les deux premiers octets de `e1` et quel format suggèrent-ils ? » CyToolsCore analyse en lecture seule les sources ouvertes. `e1` désigne la preuve principale et `e2` la comparaison lorsqu’elle est ouverte. Le fournisseur sélectionné reçoit la conversation et les résultats d’analyse utilisés dans sa réponse. La clé API et l’URL de connexion restent en mémoire pendant la session de l’application.

## Reprendre une analyse {#resume}

Une copie portable conserve l’historique des conversations dans `UserData/data/chat`, à l’intérieur de son propre dossier. Gardez `UserData/` avec l’application lorsque vous déplacez ou actualisez cette copie. Les chemins de profil ci-dessous concernent les copies installées.

Les messages et résultats d’outils sont sauvegardés localement au fil de la conversation. Sous Windows, l’historique se trouve sous `%LOCALAPPDATA%/CyLabs/CyBinaryLab/chat`. Sur les autres systèmes, il se trouve dans le sous-dossier `chat` des préférences de l’application.

Rouvrez la preuve, sélectionnez **Chat IA**, choisissez la conversation enregistrée et sélectionnez **Reprendre la conversation**. Vérifiez l’URL et ressaisissez la clé API si nécessaire. Le chat reprend le fournisseur et le modèle enregistrés. La clé d’historique tient compte des chemins normalisés et des empreintes SHA-256 des deux fichiers ouverts. Changer la comparaison ou modifier la preuve crée un historique distinct.

Attendez la fin de la recherche d’historique avant de choisir une conversation. **Nouvelle conversation** démarre un échange distinct. Si la connexion ou la recherche d’historique échoue, suivez [le dépannage du chat](doc:troubleshooting#chat). Vérifiez les octets et offsets renvoyés par les outils avant d’inclure l’interprétation d’un modèle dans un rapport.
