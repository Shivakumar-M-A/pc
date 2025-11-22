// Updated parallel_image_filter.cpp
// Adds 14 filters: blur, grayscale, edge, invert, brightness, sharpen, sepia,
// posterize, solarization, aging, vignette, cartoon, mosaic, pixel
#include <iostream>
#include <vector>
#include <cmath>
#include <chrono>
#include <string>
#include <omp.h>
#include <cstring>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using namespace std;

// Gaussian kernel params
const int KERNEL_RADIUS = 2;
const int KERNEL_SIZE = (2 * KERNEL_RADIUS) + 1;

struct Image {
    int width = 0, height = 0, channels = 0;
    unsigned char* data = nullptr;
    long long size = 0;
};

// Utility clamp
inline int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }

// Gaussian kernel generator
void createGaussianKernel(vector<double>& kernel, double sigma) {
    kernel.resize(KERNEL_SIZE * KERNEL_SIZE);
    double sum = 0;
    for (int r = -KERNEL_RADIUS; r <= KERNEL_RADIUS; ++r)
        for (int c = -KERNEL_RADIUS; c <= KERNEL_RADIUS; ++c) {
            int idx = (r + KERNEL_RADIUS) * KERNEL_SIZE + (c + KERNEL_RADIUS);
            double expv = exp(-((r * r + c * c) / (2.0 * sigma * sigma)));
            kernel[idx] = expv;
            sum += expv;
        }
    for (double& v : kernel) v /= sum;
}

// 1) Blur (Gaussian)
void applyBlur(const Image& input, Image& output, const vector<double>& kernel, int threads) {
    int rows = input.height, cols = input.width, depth = input.channels;
    vector<unsigned char> out(input.size);
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            for (int ch = 0; ch < 3 && ch < depth; ++ch) {
                double sum = 0.0;
                for (int kr = -KERNEL_RADIUS; kr <= KERNEL_RADIUS; ++kr)
                    for (int kc = -KERNEL_RADIUS; kc <= KERNEL_RADIUS; ++kc) {
                        int nr = clampi(r + kr, 0, rows - 1);
                        int nc = clampi(c + kc, 0, cols - 1);
                        long long idx = ((long long)nr * cols + nc) * depth + ch;
                        int kidx = (kr + KERNEL_RADIUS) * KERNEL_SIZE + (kc + KERNEL_RADIUS);
                        sum += (double)input.data[idx] * kernel[kidx];
                    }
                out[((long long)r * cols + c) * depth + ch] = (unsigned char)round(sum);
            }
            // if alpha channel exists, copy it unchanged
            if (depth == 4) out[((long long)r * cols + c) * depth + 3] = input.data[((long long)r * cols + c) * depth + 3];
        }
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 2) Grayscale
void applyGrayscale(const Image& input, Image& output, int threads) {
    int total = input.width * input.height;
    int depth = input.channels;
    vector<unsigned char> out(input.size);
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int i = 0; i < total; ++i) {
        int r = input.data[i * depth];
        int g = input.data[i * depth + 1];
        int b = input.data[i * depth + 2];
        unsigned char gray = (unsigned char)(0.299 * r + 0.587 * g + 0.114 * b);
        for (int c = 0; c < depth; ++c) out[i * depth + c] = (c < 3 ? gray : input.data[i * depth + c]);
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 3) Edge detection (Sobel)
void applyEdge(const Image& input, Image& output, int threads) {
    int rows = input.height, cols = input.width, depth = input.channels;
    vector<unsigned char> out(input.size, 0);
    int gx[3][3] = { {-1,0,1},{-2,0,2},{-1,0,1} };
    int gy[3][3] = { {1,2,1},{0,0,0},{-1,-2,-1} };
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int y = 1; y < rows - 1; ++y) {
        for (int x = 1; x < cols - 1; ++x) {
            double sumX = 0, sumY = 0;
            for (int ky = -1; ky <= 1; ++ky)
                for (int kx = -1; kx <= 1; ++kx) {
                    int idx = ((y + ky) * cols + (x + kx)) * depth;
                    double gray = (input.data[idx] + input.data[idx + 1] + input.data[idx + 2]) / 3.0;
                    sumX += gx[ky + 1][kx + 1] * gray;
                    sumY += gy[ky + 1][kx + 1] * gray;
                }
            int mag = clampi((int)round(sqrt(sumX * sumX + sumY * sumY)), 0, 255);
            for (int c = 0; c < depth; ++c) out[(y * cols + x) * depth + c] = mag;
        }
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 4) Invert colors
void applyInvert(const Image& input, Image& output, int threads) {
    int total = input.width * input.height, depth = input.channels;
    vector<unsigned char> out(input.size);
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int i = 0; i < total; ++i)
        for (int c = 0; c < depth; ++c)
            out[i * depth + c] = (unsigned char)(255 - input.data[i * depth + c]);

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 5) Brightness (+40)
void applyBrightness(const Image& input, Image& output, int threads) {
    int total = input.width * input.height, depth = input.channels;
    vector<unsigned char> out(input.size);
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int i = 0; i < total; ++i)
        for (int c = 0; c < depth; ++c)
            out[i * depth + c] = (unsigned char)clampi((int)input.data[i * depth + c] + 40, 0, 255);

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 6) Sharpen
void applySharpen(const Image& input, Image& output, int threads) {
    int rows = input.height, cols = input.width, depth = input.channels;
    vector<unsigned char> out(input.size, 0);
    int kernel[3][3] = { {0,-1,0},{-1,5,-1},{0,-1,0} };
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int y = 1; y < rows - 1; ++y)
        for (int x = 1; x < cols - 1; ++x)
            for (int ch = 0; ch < 3 && ch < depth; ++ch) {
                int sum = 0;
                for (int ky = -1; ky <= 1; ++ky)
                    for (int kx = -1; kx <= 1; ++kx) {
                        long long idx = ((y + ky) * cols + (x + kx)) * depth + ch;
                        sum += kernel[ky + 1][kx + 1] * input.data[idx];
                    }
                out[(y * cols + x) * depth + ch] = (unsigned char)clampi(sum, 0, 255);
            }

    // copy alpha if present
    if (depth == 4) {
#pragma omp parallel for
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < cols; ++x)
                out[(y * cols + x) * depth + 3] = input.data[(y * cols + x) * depth + 3];
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 7) Sepia
void applySepia(const Image& input, Image& output, int threads) {
    int total = input.width * input.height, depth = input.channels;
    vector<unsigned char> out(input.size);
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int i = 0; i < total; ++i) {
        int r = input.data[i * depth];
        int g = input.data[i * depth + 1];
        int b = input.data[i * depth + 2];
        int tr = clampi((int)(0.393*r + 0.769*g + 0.189*b), 0, 255);
        int tg = clampi((int)(0.349*r + 0.686*g + 0.168*b), 0, 255);
        int tb = clampi((int)(0.272*r + 0.534*g + 0.131*b), 0, 255);
        out[i * depth] = (unsigned char)tr;
        out[i * depth + 1] = (unsigned char)tg;
        out[i * depth + 2] = (unsigned char)tb;
        if (depth == 4) out[i * depth + 3] = input.data[i * depth + 3];
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 8) Posterize (reduce colors to N levels per channel)
void applyPosterize(const Image& input, Image& output, int threads, int levels = 4) {
    int total = input.width * input.height, depth = input.channels;
    vector<unsigned char> out(input.size);
    int step = 256 / levels;
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int i = 0; i < total; ++i) {
        for (int c = 0; c < 3 && c < depth; ++c) {
            int v = input.data[i * depth + c];
            int pv = (v / step) * step + step/2;
            if (pv > 255) pv = 255;
            out[i * depth + c] = (unsigned char)pv;
        }
        if (depth == 4) out[i * depth + 3] = input.data[i * depth + 3];
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 9) Solarization (invert pixels above threshold)
void applySolarize(const Image& input, Image& output, int threads, int threshold = 128) {
    int total = input.width * input.height, depth = input.channels;
    vector<unsigned char> out(input.size);
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int i = 0; i < total; ++i) {
        for (int c = 0; c < 3 && c < depth; ++c) {
            int v = input.data[i * depth + c];
            out[i * depth + c] = (unsigned char)((v > threshold) ? 255 - v : v);
        }
        if (depth == 4) out[i * depth + 3] = input.data[i * depth + 3];
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 10) Aging / Vintage (sepia + subtle noise + slight desaturation)
void applyAging(const Image& input, Image& output, int threads) {
    int total = input.width * input.height, depth = input.channels;
    vector<unsigned char> out(input.size);
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int i = 0; i < total; ++i) {
        int r = input.data[i * depth];
        int g = input.data[i * depth + 1];
        int b = input.data[i * depth + 2];

        // simple desaturation (mix with grayscale)
        unsigned char gray = (unsigned char)(0.299 * r + 0.587 * g + 0.114 * b);
        float desat = 0.25f; // amount to mix grayscale
        int rr = clampi((int)((1 - desat) * r + desat * gray), 0, 255);
        int gg = clampi((int)((1 - desat) * g + desat * gray), 0, 255);
        int bb = clampi((int)((1 - desat) * b + desat * gray), 0, 255);

        // apply light sepia tone
        int tr = clampi((int)(0.393*rr + 0.769*gg + 0.189*bb), 0, 255);
        int tg = clampi((int)(0.349*rr + 0.686*gg + 0.168*bb), 0, 255);
        int tb = clampi((int)(0.272*rr + 0.534*gg + 0.131*bb), 0, 255);

        // add subtle deterministic noise (pseudo-random from index)
        unsigned int seed = (unsigned int)i;
        seed = (seed * 1664525u + 1013904223u);
        int noise = (int)((seed >> 16) & 0xFF) - 128;
        noise = noise / 32; // small noise range [-4..4]

        out[i * depth]     = (unsigned char)clampi(tr + noise, 0, 255);
        out[i * depth + 1] = (unsigned char)clampi(tg + noise, 0, 255);
        out[i * depth + 2] = (unsigned char)clampi(tb + noise, 0, 255);
        if (depth == 4) out[i * depth + 3] = input.data[i * depth + 3];
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 11) Vignette
void applyVignette(const Image& input, Image& output, int threads, float strength = 0.6f) {
    int rows = input.height, cols = input.width, depth = input.channels;
    vector<unsigned char> out(input.size);
    float cx = cols / 2.0f, cy = rows / 2.0f;
    float maxd = sqrt(cx*cx + cy*cy);
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < cols; ++x) {
            float dx = (x - cx), dy = (y - cy);
            float d = sqrt(dx*dx + dy*dy);
            float m = (d / maxd);
            float factor = 1.0f - strength * (m * m); // smooth falloff
            factor = max(0.0f, factor);
            for (int c = 0; c < 3 && c < depth; ++c) {
                int val = (int)round(input.data[(y * cols + x) * depth + c] * factor);
                out[(y * cols + x) * depth + c] = (unsigned char)clampi(val, 0, 255);
            }
            if (depth == 4) out[(y * cols + x) * depth + 3] = input.data[(y * cols + x) * depth + 3];
        }
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 12) Cartoon (quantize colors + emphasize edges)
void applyCartoon(const Image& input, Image& output, int threads) {
    int rows = input.height, cols = input.width, depth = input.channels;
    vector<unsigned char> out(input.size);
    vector<unsigned char> edgeMask(input.size / (depth==0?1:depth)); // grayscale edge strength per pixel
    omp_set_num_threads(threads);

    // Step 1: simple edge detection magnitude (Sobel grayscale)
#pragma omp parallel for
    for (int y = 1; y < rows - 1; ++y) {
        for (int x = 1; x < cols - 1; ++x) {
            double gx = 0, gy = 0;
            for (int ky = -1; ky <= 1; ++ky)
                for (int kx = -1; kx <= 1; ++kx) {
                    int idx = ((y + ky) * cols + (x + kx)) * depth;
                    double gray = (input.data[idx] + input.data[idx + 1] + input.data[idx + 2]) / 3.0;
                    int sx = (kx * (ky == 0 ? 2 : 1)); // quick kernel
                    gx += sx * gray;
                    int sy = (ky * (kx == 0 ? 2 : 1));
                    gy += sy * gray;
                }
            int mag = clampi((int)round(sqrt(gx*gx + gy*gy)), 0, 255);
            edgeMask[y * cols + x] = (unsigned char)mag;
        }
    }

    // Step 2: color quantization (posterize-like) and overlay edges
    int levels = 6;
#pragma omp parallel for
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < cols; ++x) {
            int idxPix = (y * cols + x) * depth;
            for (int c = 0; c < 3 && c < depth; ++c) {
                int v = input.data[idxPix + c];
                int step = 256 / levels;
                int q = (v / step) * step + step/2;
                if (q > 255) q = 255;
                out[idxPix + c] = (unsigned char)q;
            }
            // darken if edge strong
            int e = edgeMask[y * cols + x];
            if (e > 60) {
                for (int c = 0; c < 3 && c < depth; ++c)
                    out[idxPix + c] = (unsigned char)clampi((int)out[idxPix + c] / 3, 0, 255);
            }
            if (depth == 4) out[idxPix + 3] = input.data[idxPix + 3];
        }
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 13) Mosaic (block averaging)
void applyMosaic(const Image& input, Image& output, int threads, int blockSize = 10) {
    int rows = input.height, cols = input.width, depth = input.channels;
    vector<unsigned char> out(input.size);
    omp_set_num_threads(threads);

#pragma omp parallel for
    for (int by = 0; by < rows; by += blockSize) {
        for (int bx = 0; bx < cols; bx += blockSize) {
            // compute average color in block
            long sumR=0, sumG=0, sumB=0;
            int count = 0;
            for (int y = by; y < min(rows, by + blockSize); ++y)
                for (int x = bx; x < min(cols, bx + blockSize); ++x) {
                    int idx = (y * cols + x) * depth;
                    sumR += input.data[idx];
                    sumG += input.data[idx + 1];
                    sumB += input.data[idx + 2];
                    count++;
                }
            unsigned char ar = (unsigned char)(sumR / max(1, count));
            unsigned char ag = (unsigned char)(sumG / max(1, count));
            unsigned char ab = (unsigned char)(sumB / max(1, count));

            for (int y = by; y < min(rows, by + blockSize); ++y)
                for (int x = bx; x < min(cols, bx + blockSize); ++x) {
                    int idx = (y * cols + x) * depth;
                    out[idx] = ar; out[idx + 1] = ag; out[idx + 2] = ab;
                    if (depth == 4) out[idx + 3] = input.data[idx + 3];
                }
        }
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// 14) Pixel (classic pixel art: downsample then nearest upsample)
void applyPixel(const Image& input, Image& output, int threads, int pixelSize = 8) {
    int rows = input.height, cols = input.width, depth = input.channels;
    vector<unsigned char> out(input.size);
    omp_set_num_threads(threads);

    // For each "pixel block", pick top-left color (or average)
#pragma omp parallel for
    for (int by = 0; by < rows; by += pixelSize) {
        for (int bx = 0; bx < cols; bx += pixelSize) {
            // use average color to avoid aliasing
            long sumR=0, sumG=0, sumB=0; int count=0;
            for (int y = by; y < min(rows, by + pixelSize); ++y)
                for (int x = bx; x < min(cols, bx + pixelSize); ++x) {
                    int idx = (y * cols + x) * depth;
                    sumR += input.data[idx]; sumG += input.data[idx + 1]; sumB += input.data[idx + 2];
                    count++;
                }
            unsigned char ar = (unsigned char)(sumR / max(1, count));
            unsigned char ag = (unsigned char)(sumG / max(1, count));
            unsigned char ab = (unsigned char)(sumB / max(1, count));

            for (int y = by; y < min(rows, by + pixelSize); ++y)
                for (int x = bx; x < min(cols, bx + pixelSize); ++x) {
                    int idx = (y * cols + x) * depth;
                    out[idx] = ar; out[idx + 1] = ag; out[idx + 2] = ab;
                    if (depth == 4) out[idx + 3] = input.data[idx + 3];
                }
        }
    }

    output = input;
    output.data = (unsigned char*)malloc(input.size);
    memcpy(output.data, out.data(), input.size);
}

// --------------------------- MAIN ---------------------------
int main(int argc, char* argv[]) {
    if (argc < 5) {
        cerr << "Usage: filter.exe <input> <output> <filter> <threads>\n";
        return 1;
    }

    string inputFile = argv[1], outputFile = argv[2], filter = argv[3];
    int threads = stoi(argv[4]);

    int w, h, ch;
    unsigned char* data = stbi_load(inputFile.c_str(), &w, &h, &ch, 0);
    if (!data) { cerr << "Failed to load image.\n"; return 1; }

    Image input{ w, h, ch, data, (long long)w * h * ch };
    vector<double> kernel; createGaussianKernel(kernel, 1.5);

    cout << "Image loaded: " << w << "x" << h << " (" << ch << " channels)\n";

    // Sequential (Ts)
    cout << "\n--- Sequential Run ---\n";
    Image seq;
    auto t1 = chrono::high_resolution_clock::now();

    if (filter == "blur") applyBlur(input, seq, kernel, 1);
    else if (filter == "grayscale") applyGrayscale(input, seq, 1);
    else if (filter == "edge") applyEdge(input, seq, 1);
    else if (filter == "invert") applyInvert(input, seq, 1);
    else if (filter == "brightness") applyBrightness(input, seq, 1);
    else if (filter == "sharpen") applySharpen(input, seq, 1);
    else if (filter == "sepia") applySepia(input, seq, 1);
    else if (filter == "posterize") applyPosterize(input, seq, 1, 4);
    else if (filter == "solarize") applySolarize(input, seq, 1, 128);
    else if (filter == "aging") applyAging(input, seq, 1);
    else if (filter == "vignette") applyVignette(input, seq, 1, 0.6f);
    else if (filter == "cartoon") applyCartoon(input, seq, 1);
    else if (filter == "mosaic") applyMosaic(input, seq, 1, 10);
    else if (filter == "pixel") applyPixel(input, seq, 1, 8);
    else { cerr << "Invalid filter\n"; stbi_image_free(data); return 1; }

    auto t2 = chrono::high_resolution_clock::now();
    double Ts = chrono::duration<double>(t2 - t1).count();
    cout << "Time (Ts): " << Ts << " seconds\n";

    // Parallel Tests
    cout << "\n--- Parallel Results (Max Threads: " << threads << ") ---\n";
    for (int p = 2; p <= threads; p *= 2) {
        Image out;
        auto s = chrono::high_resolution_clock::now();

        if (filter == "blur") applyBlur(input, out, kernel, p);
        else if (filter == "grayscale") applyGrayscale(input, out, p);
        else if (filter == "edge") applyEdge(input, out, p);
        else if (filter == "invert") applyInvert(input, out, p);
        else if (filter == "brightness") applyBrightness(input, out, p);
        else if (filter == "sharpen") applySharpen(input, out, p);
        else if (filter == "sepia") applySepia(input, out, p);
        else if (filter == "posterize") applyPosterize(input, out, p, 4);
        else if (filter == "solarize") applySolarize(input, out, p, 128);
        else if (filter == "aging") applyAging(input, out, p);
        else if (filter == "vignette") applyVignette(input, out, p, 0.6f);
        else if (filter == "cartoon") applyCartoon(input, out, p);
        else if (filter == "mosaic") applyMosaic(input, out, p, 10);
        else if (filter == "pixel") applyPixel(input, out, p, 8);

        auto e = chrono::high_resolution_clock::now();
        double Tp = chrono::duration<double>(e - s).count();
        double S = (Tp > 1e-12) ? (Ts / Tp) : 0.0;
        double E = S / (double)p;

        cout << "Threads (P=" << p << "):\n";
        cout << "  Time (Tp): " << Tp << " s\n";
        cout << "  Speedup (S): " << S << "\n";
        cout << "  Efficiency (E): " << E << "\n";

        if (p == threads) {
            // write output PNG
            stbi_write_png(outputFile.c_str(), w, h, ch, out.data, w * ch);
        }
        if (out.data) free(out.data);
    }

    stbi_image_free(data);
    if (seq.data) free(seq.data);
    cout << "\nSaved: " << outputFile << endl;
    return 0;
}
