---
id: mcp
title: Connecter un client MCP
description: Configurer stdio et récupérer les résultats des jobs CyToolsCore.
section: Intégration
order: 30
previous: chat
next: library
sourceRevision: 4
---

## Configurer stdio {#configuration}

Ouvrez les preuves et choisissez **MCP → Copier la configuration client**. Ajoutez l’entrée `cybinarylab` aux réglages MCP de votre client. Le client lance `cybinarylab-mcp` avec un argument `--file` par fichier autorisé. Relancez le serveur après toute modification de cette liste.

Le serveur identifie les preuves autorisées par des identifiants opaques. Cet hôte désactive l’import, l’export de fichiers et le partage des tâches. Lancez `cybinarylab-mcp --version` pour connaître les versions de CyToolsCore et CyMCPSDK chargées.

Utilisez la configuration copiée par votre installation afin que les chemins de l’exécutable et des fichiers soient corrects. Un client stdio démarre lui-même le serveur ; il ne se connecte pas à une adresse HTTP. Si le serveur ne démarre pas, [vérifiez son chemin et ses arguments de fichiers](doc:troubleshooting#mcp).

## Envoyer une analyse et lire son résultat {#jobs}

Le serveur distribué active Code Mode et expose d’abord six outils. `--no-code-mode` conserve les cinq outils de découverte et de ressources. Appelez
`cy_tools_search({view:"categories"})` pour connaître les catégories et leurs comptes,
puis `cy_tools_search({category:"operations",query:"bytes"})` pour trouver une fonction.
Chargez son schéma avec `cy_tools_describe({name:"operations.read_bytes"})`.

1. Utilisez `cy_tools_call` avec `name:"operations.list_evidence"` et `arguments:{"parameters":{}}` pour connaître les identifiants de preuve.
2. Appelez `operations.read_bytes` par cette passerelle avec `arguments:{"parameters":{"evidence":"e1","offset":0,"length":2}}`.
3. Lisez `jobId` dans `structuredContent.result`, puis appelez `jobs.get_job` par `cy_tools_call` avec `arguments:{"jobId":"IDENTIFIANT_REÇU"}`. Utilisez `outputs` quand le job est `Completed` ou consultez `error` en cas d’échec.
4. Appelez `tasks.finish_task` par la passerelle lorsque vous avez récupéré les résultats. La déconnexion du client libère ses tâches temporaires.

`tool.can_run` vérifie les paramètres et le backend ; `jobs.cancel_job` demande l’annulation.
Les opérations utilisent le backend natif et la priorité `Normal`. Le serveur annonce les outils d’exécutables lorsque leurs backends optionnels sont disponibles.
Avec `--direct-tools`, les anciens noms `op_*` et `cy_*` restent directement disponibles.

## Filtrer et enchaîner les résultats {#gateway}

Ajoutez `grep:{text:"offset",limit:10,context_lines:1}` à `cy_tools_call` lors de la
lecture d’un job terminé. Seules les lignes correspondantes et leur contexte sont
transmises à l’agent. Continuez avec `cy_resources_grep` en conservant `resource.uri`,
`nextCursor` et toutes les options de recherche. Le résultat est conservé de façon
privée ; l’analyse n’est pas relancée.

Code Mode est activé par défaut : `cy_tools_execute` peut
enchaîner les API découvertes en JavaScript embarqué et ne retourner que la valeur
finale utile. L’application l’exécute sans Node.js ni shell. Les cinq outils
individuels de découverte, d’appel et de ressources restent utilisables sans Code Mode.

L’index documentaire embarqué expose les liens avec
`cy_tools_search({view:"documentation"})`. Seules les entrées `readable:true` sont
lisibles avec `cy_resources_read`. L’index ne télécharge pas les liens et ne lit aucun contenu documentaire au démarrage. Le guide et le texte CyDoc sont des ressources explicites. Utilisez `--config` pour personnaliser cet index.
Les agents CLI externes utilisent leur configuration MCP stdio native.

```diagram
{"type":"sequence","title":"Récupérer un résultat d’analyse asynchrone","description":"L’opération renvoie un identifiant de job. Le client interroge ce job jusqu’à sa réussite ou son échec, lit sa sortie, puis libère la tâche.","actors":[{"id":"client","label":"Client MCP"},{"id":"server","label":"Serveur CyBinaryLab"}],"messages":[{"from":"client","to":"server","label":"operations.read_bytes"},{"from":"server","to":"client","label":"jobId","reply":true},{"from":"client","to":"server","label":"jobs.get_job(jobId), répéter si en attente"},{"from":"server","to":"client","label":"Completed + outputs, ou error","reply":true},{"from":"client","to":"server","label":"tasks.finish_task"}]}
```
