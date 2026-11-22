# Build the CyBinaryLab manual

Use Node.js 22+ and [CyDoc 0.1.0](https://github.com/MrMybal/CyDoc/tree/93f64486d61dae27a94ae1e5a05a20f6edd99914). From the repository root, set `CYDOC_CHECKOUT` to a writable built CyDoc checkout with its npm dependencies installed, then run these PowerShell commands.

```powershell
node "$env:CYDOC_CHECKOUT/tools/cli.mjs" build .CyDocBuild/cydoc.config.json
node "$env:CYDOC_CHECKOUT/tools/cli.mjs" check .CyDocBuild/cydoc.config.json
```

Edit the English and French source pages under `manual/`. Keep the page IDs and section anchors consistent. Regenerate the complete `Documentation/` folder and open `Documentation/Documentation.html` directly in a browser.
