# CyBinaryLab 0.5.3

[English](VERSION.md)

- CyMCPSDK 0.8.0 avec Code Mode embarqué activé par défaut, sans Node.js ni processus auxiliaire.
- Découverte à la demande, comptes par catégorie et grep natif avec contexte et pagination sur un résultat privé conservé.
- Guide agent embarqué et texte complet CyDoc exposés par un index documentaire différé ; aucun corps de document n’est chargé pendant la découverte.
- Session CyInsight partagée appartenant à l’application, avec noms de traces statiques et sans données applicatives.
- Options explicites sans Code Mode et MCP direct, avec périmètre des preuves en lecture seule, schémas et annulations préservés.
- Distributions Windows x64 et Linux x64 recompilées localement avec LIEF 1.0.0 et Capstone 5.0.7. qpdf et JPEG restent optionnels.

Windows et Ubuntu 24.04 x64 (glibc 2.39+) sont les cibles de distribution. L’intégration agent portable prend aussi en charge Android ARM64 API 26 avec le NDK 27.2.
Consultez le [guide de l’application](app/README.md) et le [guide agent](app/AgentGuide.md) pour la configuration et les chaînes d’API.
