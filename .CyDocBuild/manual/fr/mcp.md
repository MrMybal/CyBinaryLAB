---
id: mcp
title: Connecter un client MCP
description: Configurer stdio et récupérer les résultats des jobs CyToolsCore.
section: Intégration
order: 30
previous: chat
next: library
sourceRevision: 2
---

## Configurer stdio {#configuration}

Ouvrez les preuves et choisissez **MCP → Copier la configuration client**. Ajoutez l’entrée `cybinarylab` aux réglages MCP de votre client. Le client lance `cybinarylab-mcp` avec un argument `--file` par fichier autorisé. Relancez le serveur après toute modification de cette liste.

Le serveur identifie les preuves autorisées par des identifiants opaques. Cet hôte désactive l’import, l’export de fichiers et le partage des tâches. Lancez `cybinarylab-mcp --version` pour connaître les versions de CyToolsCore et CyMCPSDK chargées.

Utilisez la configuration copiée par votre installation afin que les chemins de l’exécutable et des fichiers soient corrects. Un client stdio démarre lui-même le serveur ; il ne se connecte pas à une adresse HTTP. Si le serveur ne démarre pas, [vérifiez son chemin et ses arguments de fichiers](doc:troubleshooting#mcp).

## Envoyer une analyse et lire son résultat {#jobs}

1. Appelez `op_list_evidence` avec `{"parameters":{}}` pour connaître les identifiants de preuve.
2. Appelez une opération comme `op_read_bytes` avec `{"parameters":{"evidence":"e1","offset":0,"length":2}}`.
3. Lisez `jobId` dans `structuredContent.result` et transmettez-le à `cy_get_job`. Utilisez `outputs` quand le job est `Completed` ou consultez `error` en cas d’échec.
4. Appelez `cy_finish_task` lorsque vous avez récupéré les résultats. La déconnexion du client libère ses tâches temporaires.

`cy_can_run` vérifie les paramètres et le backend choisi. `cy_cancel_job` demande l’annulation. Les opérations utilisent le backend natif et la priorité `Normal`. Le serveur annonce les outils d’analyse d’exécutables lorsque les backends optionnels correspondants sont disponibles.

```diagram
{"type":"sequence","title":"Récupérer un résultat d’analyse asynchrone","description":"L’opération renvoie un identifiant de job. Le client interroge ce job jusqu’à sa réussite ou son échec, lit sa sortie, puis libère la tâche.","actors":[{"id":"client","label":"Client MCP"},{"id":"server","label":"Serveur CyBinaryLab"}],"messages":[{"from":"client","to":"server","label":"op_read_bytes(parameters)"},{"from":"server","to":"client","label":"jobId","reply":true},{"from":"client","to":"server","label":"cy_get_job(jobId), répéter si en attente"},{"from":"server","to":"client","label":"Completed + outputs, ou error","reply":true},{"from":"client","to":"server","label":"cy_finish_task"}]}
```
