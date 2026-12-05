# Prepare a local release / Préparer une release locale

Build/test Windows x64 and Linux x64 locally using [the application guide](../app/README.md), then regenerate and verify the bilingual CyDoc export. Linux targets Ubuntu 24.04+ (glibc 2.39). Both platforms include LIEF 1.0.0 and Capstone 5.0.7; qpdf/JPEG coefficient analysis remain optional.

Use matching CLI/UI binaries from the latest compatible **published** [CyInstaller release](https://github.com/MrMybal/CyInstaller/releases/tag/v0.1.1). Verify engine ZIPs against both GitHub asset SHA-256 digests and the official `SHA256SUMS.txt` before execution. [engine-version.json](engine-version.json) records the verified inputs for 0.5.3. Keep matching source files for license notices.

The common `cyinstaller.json` explicitly sets `signing.mode: "github"`: GitHub, HTTPS and SHA-256, without cryptographic release signatures or signing keys. The permanent identity remains `mrmybal.cybinarylab`. The Linux-only profile uses the same policy.

## Installation layout

Windows EXE and Linux RUN keep the real name CyBinaryLab, the existing `{programs}` parent and `install.allow_custom_dir: true`. Do not impose Program Files or add an installer suffix. Both packaging scripts check this contract with `Validate-Layout.cmake` before staging. Native DEB files retain their package-owned system location and stable application ID; RUN provides a custom Linux destination.

Existing installations keep their recorded directory. A default change does not move them. Use data-preserving uninstall/reinstall for relocation; do not rename folders, edit receipts/registry or append a suffix to bypass an occupied target. See the [manual](../Documentation/Documentation.html#/en/overview/workspace).

Les setups EXE/RUN conservent le vrai nom CyBinaryLab, le parent `{programs}` et le choix d’un dossier personnalisé. Les deux scripts vérifient ce contrat avant paquetage. Le DEB garde son emplacement géré par APT. Pour déplacer une installation, utilisez la désinstallation/réinstallation conservant les données ; ne modifiez pas les reçus/registre et ne contournez pas un dossier occupé par un suffixe.

## Package locally

Adapt the paths and use fresh output directories:

```powershell
./.cyinstaller/Build-Release.ps1 -BuildDirectory build/windows `
  -CyInstallerSource ../CyInstaller -EngineDirectory build/tools/windows `
  -OutputDirectory build/packages-windows
```

```sh
bash .cyinstaller/Build-Release-Linux.sh build/linux ../CyInstaller \
  build/tools/linux build/packages-linux
```

Windows also accepts `-CMake`. Linux can select another manifest with `CYBINARYLAB_INSTALLER_MANIFEST`. The optional final Linux argument / Windows `-PreviousUpdate` takes previous metadata from the **same** trust line; omit old Ed25519 metadata for this first GitHub-mode release.

Windows produces an offline EXE; Linux produces an offline RUN and a DEB (`cybinarylab` under `/opt/mrmybal.cybinarylab`). DEB updates install the verified local package through APT, without a publisher APT repository. Each OS also produces an installed payload, complete portable ZIP, portable update payload and engine ZIP.

```powershell
./.cyinstaller/Finalize-Release.ps1 -WindowsRelease build/packages-windows `
  -LinuxRelease build/packages-linux -CyInstaller build/tools/windows/cyinstall.exe `
  -OutputDirectory out/release-0.5.3/publish
```

The finalizer checks identity, version and a byte-identical common manifest, combines both platforms in `update.json` and writes `SHA256SUMS.txt`. No `update.json.sig` is produced. Complete `*-portable.zip` archives are for users; publish `*-portable-payload.zip` too.

## Test and publish

Test the actual EXE/RUN/DEB and extracted portables: local `_cyinstall` engine, startup/confirm, normal close/relaunch, update, tamper rejection, rollback, two independent portable copies, relocation and preserved data. Portable settings remain in `UserData/config/settings.ini` and cases/chat in `UserData/data`. Keep the whole folder together and preserve Linux executable permissions when extracting.

Run Gitleaks on publishable sources, Git history intended for push and extracted deliverables. Keep reports and private fixtures outside publication files. Commit using the usual user identity/noreply email and `[skip ci]`; inspect workflow triggers before pushing the commit/tag and publishing. Verify GitHub asset SHA-256 values before deleting older releases. Preserve Git history/tags and legacy trust-control documents. No GitHub Actions is required.

The distribution repository is public. Offline packages and manual checks work without GitHub authentication; these unchanged binaries still disable automatic checks. Keep authentication tokens out of payloads. If future assets become private, the engine cannot authenticate to them.

## Migration from Ed25519

Published 0.5.0 and local Ed25519 builds intentionally reject an ordinary update to GitHub trust. Close and back up the data, uninstall **keeping user data**, then install the new offline setup afresh. Portable users extract a new complete ZIP into a separate folder and transfer **only UserData/**. Never alter old trust state to bypass verification. See the [English migration guide](../Documentation/Documentation.html#/en/overview/updates).

## Consignes françaises

Compilez et testez localement les deux plateformes, avec le WSL existant pour Linux. Vérifiez les empreintes des moteurs officiels, puis utilisez les commandes ci-dessus avec des dossiers neufs. Le mode explicite `github` repose sur GitHub, HTTPS et SHA-256, sans clé ni signature cryptographique de release.

Le manifeste conserve l’identité et les chemins de données. Il active EXE, RUN, DEB et portables complets ; le DEB utilise APT sur un fichier local vérifié, sans dépôt éditeur. Le finaliseur réunit les plateformes dans `update.json` et produit les sommes SHA-256. Publiez les payloads portables avec les ZIP complets.

Testez les vrais paquets, la relance, les données, le rejet des fichiers altérés, le retour arrière et l’isolation des copies portables après déplacement. Passez Gitleaks sur les sources, l’historique et les livrables extraits. Gardez les rapports hors des paquets et utilisez `[skip ci]` après inspection des déclencheurs ; aucune étape ne demande GitHub Actions.

La 0.5.0 Ed25519 refuse le changement vers GitHub par mise à jour ordinaire. Sauvegardez, désinstallez **sans effacer les données**, puis installez à neuf ; pour un portable, transférez seulement `UserData/` dans une extraction distincte. Voir la [migration française](../Documentation/Documentation.html#/fr/overview/updates). Le dépôt de distribution est public : téléchargements hors ligne et recherches manuelles sont accessibles sans authentification GitHub ; les recherches automatiques restent désactivées dans les binaires existants.
