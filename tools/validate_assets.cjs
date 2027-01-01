const fs = require("node:fs");
const validator = require("gltf-validator");
async function verify() {
    const inputs = process.argv.slice(2);
    if (!inputs.length) throw Error("No .glb assets supplied");
    for (const uri of inputs) {
        const result = await validator.validateBytes(new Uint8Array(fs.readFileSync(uri)), { uri });
        const { numErrors, numWarnings, messages } = result.issues;
        console.log(uri, numErrors, "errors", numWarnings, "warnings");
        if (numErrors || numWarnings) {
            console.error(messages.filter(m => m.severity < 2));
            process.exitCode = 1;
        }
    }
}
verify().catch(error => { console.error(error); process.exitCode = 1; });
