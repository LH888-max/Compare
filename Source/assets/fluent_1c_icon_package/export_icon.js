const fs = require('fs');
const path = require('path');
const sharp = require('sharp');

const outputDir = __dirname;
const source = fs.readFileSync(path.join(outputDir, 'app_icon_fluent_1c.svg'));
const sizes = [16, 24, 32, 48, 64, 128, 256, 512, 1024];

async function main() {
  for (const size of sizes) {
    await sharp(source, { density: 192 })
      .resize(size, size, { fit: 'fill' })
      .png({ compressionLevel: 9 })
      .toFile(path.join(outputDir, `app_icon_fluent_1c_${size}.png`));
  }
}

main().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
