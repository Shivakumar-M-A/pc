const express = require('express');
const multer = require('multer');
const path = require('path');
const fs = require('fs');
const { spawn } = require('child_process');

const router = express.Router();
const UPLOAD_DIR = path.join(__dirname, '..', '..', 'uploads');
const FILTERED_DIR = path.join(__dirname, '..', '..', 'filtered');
[UPLOAD_DIR, FILTERED_DIR].forEach(d => { if (!fs.existsSync(d)) fs.mkdirSync(d); });

const storage = multer.diskStorage({
    destination: (_, __, cb) => cb(null, UPLOAD_DIR),
    filename: (_, file, cb) => cb(null, Date.now() + path.extname(file.originalname))
});
const upload = multer({ storage });

router.post('/', upload.single('image'), (req, res) => {
    const { filter, threads } = req.body;
    const input = req.file.path;
    const output = path.join(FILTERED_DIR, Date.now() + '.png');
    const execPath = path.join(__dirname, '..', '..', 'cpp', 'filter.exe');

    const proc = spawn(execPath, [input, output, filter, threads || '4']);
    let stdout = '', stderr = '';
    proc.stdout.on('data', d => stdout += d.toString());
    proc.stderr.on('data', d => stderr += d.toString());
    proc.on('close', code => {
        if (code !== 0) return res.status(500).json({ error: stderr || stdout });
        res.json({ filteredImage: `/filtered/${path.basename(output)}`, stdout });
    });
});

module.exports = router;
