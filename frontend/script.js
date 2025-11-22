// frontend/script.js (updated parser + debugging)
const form = document.getElementById('uploadForm');
const imageInput = document.getElementById('imageInput');
const originalImg = document.getElementById('originalImg');
const filteredImg = document.getElementById('filteredImg');
const consoleOutput = document.getElementById('consoleOutput');
const progressBar = document.getElementById('progressBar');
const downloadBtn = document.getElementById('downloadBtn');
const themeToggle = document.getElementById('themeToggle');
let chart;

// theme handling (unchanged)
themeToggle.addEventListener('click', () => {
    const body = document.body;
    body.classList.toggle('dark-mode');
    body.classList.toggle('light-mode');
    themeToggle.textContent = body.classList.contains('dark-mode')
        ? '☀️ Light Mode'
        : '🌙 Dark Mode';
    localStorage.setItem('theme', body.classList.contains('dark-mode') ? 'dark' : 'light');
});
window.addEventListener('DOMContentLoaded', () => {
    const saved = localStorage.getItem('theme');
    if (saved === 'dark') {
        document.body.classList.add('dark-mode');
        document.body.classList.remove('light-mode');
        themeToggle.textContent = '☀️ Light Mode';
    }
});

// submit handler
form.addEventListener('submit', async e => {
    e.preventDefault();
    const file = imageInput.files[0];
    if (!file) return alert('Select an image first.');
    originalImg.src = URL.createObjectURL(file);
    filteredImg.src = '';
    downloadBtn.classList.add('d-none');
    consoleOutput.textContent = '';
    progressBar.style.width = '10%';

    const formData = new FormData();
    formData.append('image', file);
    formData.append('filter', document.getElementById('filterSelect').value);
    formData.append('threads', document.getElementById('threads').value);

    progressBar.style.width = '40%';

    try {
        const res = await fetch('/api/filter', { method: 'POST', body: formData });
        progressBar.style.width = '70%';
        const data = await res.json();

        if (!res.ok) throw new Error(data.error || 'Processing failed.');

        // show raw stdout and save to UI
        consoleOutput.textContent = data.stdout || 'No stdout returned';
        console.log('RAW STDOUT FROM C++:\n', data.stdout);

        // update images & download
        filteredImg.src = data.filteredImage + '?t=' + Date.now();
        downloadBtn.href = data.filteredImage;
        downloadBtn.textContent = "Download Filtered Image";
        downloadBtn.classList.remove('d-none');

        // parse performance
        const perfData = parsePerformanceData(data.stdout || '');
        console.log('PARSED PERFORMANCE DATA:', perfData);
        if (perfData && perfData.entries && perfData.entries.length) {
            drawPerformanceChart(perfData);
        } else {
            // show message in consoleOutput if no performance data found
            consoleOutput.textContent += '\n\n(No performance blocks parsed — check raw stdout in browser console.)';
            if (chart) { chart.destroy(); chart = null; } // clear chart if nothing meaningful
        }

        progressBar.style.width = '100%';
        setTimeout(() => progressBar.style.width = '0%', 1200);

    } catch (err) {
        consoleOutput.textContent = '❌ ' + err.message;
        progressBar.style.width = '0%';
    }
});

/*
 Robust parser that extracts:
  - Ts (sequential time)
  - an array of thread entries with fields: threads, time, speedup, efficiency
 It tolerates extra whitespace, "s" suffix, occasional different capitalization.
*/
function parsePerformanceData(text) {
    if (!text || !text.trim()) return null;

    // Normalize newlines
    const t = text.replace(/\r\n/g, '\n');

    // 1) Try to find Ts (sequential time)
    const tsMatch = t.match(/Time\s*\(Ts\)\s*:\s*([0-9]*\.?[0-9]+)\s*(?:seconds|s)?/i);
    const Ts = tsMatch ? parseFloat(tsMatch[1]) : null;

    // 2) Find thread blocks. We capture from "Threads (P=X):" until next "Threads (P=" or end
    const blocks = [];
    const blockRegex = /Threads\s*\(P\s*=\s*(\d+)\)\s*:\s*([\s\S]*?)(?=\n\s*Threads\s*\(P\s*=|\n\s*$)/gi;
    let m;
    while ((m = blockRegex.exec(t)) !== null) {
        const threads = parseInt(m[1], 10);
        const blockText = m[2];

        // within a block, try to find Tp, Speedup and Efficiency
        const tpMatch = blockText.match(/Time\s*\(Tp\)\s*:\s*([0-9]*\.?[0-9]+)\s*(?:s|seconds)?/i);
        const spMatch = blockText.match(/Speedup\s*\(S\)\s*:\s*([0-9]*\.?[0-9]+)/i);
        const efMatch = blockText.match(/Efficiency\s*\(E\)\s*:\s*([0-9]*\.?[0-9]+)/i);

        const entry = {
            threads,
            time: tpMatch ? parseFloat(tpMatch[1]) : null,
            speedup: spMatch ? parseFloat(spMatch[1]) : null,
            efficiency: efMatch ? parseFloat(efMatch[1]) : null,
            raw: blockText.trim()
        };
        blocks.push(entry);
    }

    // Fallback: If no blocks found, try a permissive single-line regex for any P=(\d+)
    if (blocks.length === 0) {
        const fallback = [];
        const lineRegex = /Threads\s*\(P\s*=\s*(\d+)\)[\s\S]*?Time\s*\(Tp\)\s*:\s*([0-9]*\.?[0-9]+)/gi;
        let mm;
        while ((mm = lineRegex.exec(t)) !== null) {
            fallback.push({ threads: parseInt(mm[1], 10), time: parseFloat(mm[2]), speedup: null, efficiency: null, raw: '' });
        }
        if (fallback.length) blocks.push(...fallback);
    }

    // Sort by thread count ascending
    blocks.sort((a, b) => a.threads - b.threads);

    if (!blocks.length) return null;
    return { Ts, entries: blocks };
}

// Draw Chart.js chart (Speedup & Efficiency). Accepts perfData returned above.
function drawPerformanceChart(perfData) {
    const entries = perfData.entries;

    // if speedup/eff values are mostly null, compute speedup from Ts/time if Ts exists
    const haveSpeedup = entries.some(e => e.speedup != null);
    if (!haveSpeedup && perfData.Ts) {
        entries.forEach(e => {
            if (e.time && perfData.Ts) e.speedup = perfData.Ts / e.time;
            if (e.speedup != null) e.efficiency = e.speedup / e.threads;
        });
    }

    // Prepare arrays
    const labels = entries.map(e => e.threads);
    const speedupData = entries.map(e => (e.speedup == null ? NaN : e.speedup));
    const effData = entries.map(e => (e.efficiency == null ? NaN : e.efficiency));

    const ctx = document.getElementById('perfChart');
    if (chart) chart.destroy();

    chart = new Chart(ctx, {
        type: 'line',
        data: {
            labels,
            datasets: [
                {
                    label: 'Speedup (S)',
                    data: speedupData,
                    borderWidth: 3,
                    borderColor: '#007bff',
                    tension: 0.2,
                    spanGaps: true
                },
                {
                    label: 'Efficiency (E)',
                    data: effData,
                    borderWidth: 3,
                    borderColor: '#28a745',
                    tension: 0.2,
                    spanGaps: true
                }
            ]
        },
        options: {
            responsive: true,
            plugins: {
                legend: { position: 'bottom' },
                title: { display: true, text: 'Parallel Performance Analysis' }
            },
            scales: {
                x: { title: { display: true, text: 'Threads (P)' } },
                y: { title: { display: true, text: 'Value' }, beginAtZero: true }
            }
        }
    });
}
