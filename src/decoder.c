#include <ctype.h>
#include <math.h>
#include <memory.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/**
 * Here define the size of a MCU (Minimum Coded Unit) in JPEG,
 * which is 8x8 in normal.
 */
#define H 8
#define W 8

/* Quantization table */
int16_t Qt_luminance[8][8] = {
    {16, 11, 10, 16, 24, 40, 51, 61},
    {12, 12, 14, 19, 26, 58, 60, 55},
    {14, 13, 16, 24, 40, 57, 69, 56},
    {14, 17, 22, 29, 51, 87, 80, 62},
    {18, 22, 37, 56, 68, 109, 103, 77},
    {24, 35, 55, 64, 81, 104, 113, 92},
    {49, 64, 78, 87, 103, 121, 120, 101},
    {72, 92, 95, 98, 112, 100, 103, 99}};

int16_t Qt_chrominance[8][8] = {
    {17, 18, 24, 47, 99, 99, 99, 99},
    {18, 21, 26, 66, 99, 99, 99, 99},
    {24, 26, 56, 99, 99, 99, 99, 99},
    {47, 66, 99, 99, 99, 99, 99, 99},
    {99, 99, 99, 99, 99, 99, 99, 99},
    {99, 99, 99, 99, 99, 99, 99, 99},
    {99, 99, 99, 99, 99, 99, 99, 99},
    {99, 99, 99, 99, 99, 99, 99, 99}};

/* Ziz-Zag order table */
const int16_t ZZTable[8][8] = {
    {0, 1, 5, 6, 14, 15, 27, 28},
    {2, 4, 7, 13, 16, 26, 29, 42},
    {3, 8, 12, 17, 25, 30, 41, 43},
    {9, 11, 18, 24, 31, 40, 44, 53},
    {10, 19, 23, 32, 39, 45, 52, 54},
    {20, 22, 33, 38, 46, 51, 55, 60},
    {21, 34, 37, 47, 50, 56, 59, 61},
    {35, 36, 48, 49, 57, 58, 62, 63}};

/* Force struct to align at size of one byte. */
#pragma pack(1)

/* Struct for BMP header */
typedef struct {
    /* bitmapFileHeader */
    uint16_t bfType;        // 2 bytes, should equal = 0x4d42 = {'B','M'}
    uint32_t bfSize;        // 4 bytes
    uint16_t bfReserved1;   // 2 bytes
    uint16_t bfReserved2;   // 2 bytes
    uint32_t bfOffsetBits;  // 4 bytes

    /* bitmapInfoHeader */
    uint32_t biSize;             // 4 bytes
    uint32_t biWidth;            // 4 bytes
    uint32_t biHeight;           // 4 bytes
    uint16_t biPlanes;           // 2 bytes
    uint16_t biBitPerPixel;      // 2 bytes
    uint32_t biCompression;      // 4 bytes
    uint32_t biImageSize;        // 4 bytes
    uint32_t biXPixPerMeter;     // 4 bytes
    uint32_t biYPixPerMeter;     // 4 bytes
    uint32_t biColorsUsed;       // 4 bytes
    uint32_t biColorsImportant;  // 4 bytes
} BMPheader;

/* Array of struct for RGB */
typedef struct {
    uint8_t **B;
    uint8_t **G;
    uint8_t **R;
} RGB;

/* Array of struct for YCbCr */
typedef struct {
    float **Y;
    float **Cb;
    float **Cr;
} YCbCr;

/* Struct for a BMP file */
typedef struct {
    BMPheader header;
    RGB pixel;
} BMPImage;

/* Struct for Huffman tree */
typedef struct node {
    int16_t symbol;
    int32_t freq;
    struct node *lchild;
    struct node *rchild;
} Node;

/* Struct to store Huffman table */
typedef struct {
    int16_t symbol;
    int16_t *HCode;
    int16_t len;
} HuffTable;

/// @brief Create a new node for Huffman tree.
/// @return A new node that initialize with given values.
Node *newNode(int16_t symbol, int32_t freq, Node *lchild, Node *rchild) {
    /* Allocate memory for a new node */
    Node *node = malloc(sizeof(Node));
    node->symbol = symbol;
    node->freq = freq;
    node->lchild = lchild;
    node->rchild = rchild;
    return node;
}

/* Compare function for qsort */
int cmp(const void *a, const void *b) {
    Node *pa = (Node *)a;
    Node *pb = (Node *)b;
    /* Three-way comparison (negative / zero / positive) as required by qsort():
     * sort by frequency in descending order, ties broken by symbol in descending order.
     * The original version returned only 0/1, which happened to work with glibc's
     * merge sort but is undefined behaviour and breaks on other C libraries. */
    if (pa->freq != pb->freq)
        return (pb->freq > pa->freq) - (pb->freq < pa->freq);
    return (pb->symbol > pa->symbol) - (pb->symbol < pa->symbol);
}

/// @brief Compare two numbers.
/// @return Return the bigger one.
static inline float max(float a, float b) {
    return a > b ? a : b;
}

/// @brief Compare two numbers.
/// @return Return the smaller one.
static inline float min(float a, float b) {
    return a > b ? b : a;
}

/// @brief Allocate a 2D array.
/// @param size Size of array's data type (ex. sizeof(char) == 1).
/// @param I Size of dim 2.
/// @param J Size of dim 1.
/// @return A 2D array.
void **alloc_2D_arr(int size, int I, int J) {
    int addressSize = sizeof(uint8_t *);  // Variable's address size in this environment.
    void **arr = calloc(addressSize, I);
    for (int i = 0; i < I; i++) {
        arr[i] = calloc(size, J);
    }
    return arr;
}

/// @brief Allocate a 3D array.
/// @param size Size of array's data type (ex. sizeof(char) == 1).
/// @param I Size of dim 3.
/// @param J Size of dim 2.
/// @param K Size of dim 1.
/// @return A 3D array.
void ***alloc_3D_arr(int size, int I, int J, int K) {
    int addressSize = sizeof(uint8_t *);  // Variable's address size in this environment.
    void ***arr = calloc(addressSize, I);
    for (int i = 0; i < I; i++) {
        arr[i] = calloc(addressSize, J);
        for (int j = 0; j < J; j++) {
            arr[i][j] = calloc(size, K);
        }
    }
    return arr;
}

/// @brief Allocate a 4D array.
/// @param size Size of array's data type (ex. sizeof(char) == 1).
/// @param I Size of dim 4.
/// @param J Size of dim 3.
/// @param K Size of dim 2.
/// @param L Size of dim 1.
/// @return A 4D array.
void ****alloc_4D_arr(int size, int I, int J, int K, int L) {
    int addressSize = sizeof(uint8_t *);  // Variable's address size in this environment.
    void ****arr = calloc(addressSize, I);
    for (int i = 0; i < I; i++) {
        arr[i] = calloc(addressSize, J);
        for (int j = 0; j < J; j++) {
            arr[i][j] = calloc(addressSize, K);
            for (int k = 0; k < K; k++) {
                arr[i][j][k] = calloc(size, L);
            }
        }
    }
    return arr;
}

/// @brief Free allocation of 2D array.
/// @param arr Address of your array.
/// @param I Size of dim 2.
void free_2D_arr(void **arr, int I) {
    for (int i = 0; i < I; i++) {
        free(arr[i]);
    }
    free(arr);
}

/// @brief Free allocation of 3D array.
/// @param arr Address of your array.
/// @param I Size of dim 3.
/// @param J Size of dim 2.
void free_3D_arr(void ***arr, int I, int J) {
    for (int i = 0; i < I; i++) {
        for (int j = 0; j < J; j++) {
            free(arr[i][j]);
        }
        free(arr[i]);
    }
    free(arr);
}

/// @brief Free allocation of 4D array.
/// @param arr Address of your array.
/// @param I Size of dim 4.
/// @param J Size of dim 3.
/// @param K Size of dim 2.
void free_4D_arr(void ****arr, int I, int J, int K) {
    for (int i = 0; i < I; i++) {
        for (int j = 0; j < J; j++) {
            for (int k = 0; k < K; k++) {
                free(arr[i][j][k]);
            }
            free(arr[i][j]);
        }
        free(arr[i]);
    }
    free(arr);
}

/// @brief Set BMP header for output BMP file.
void setBMPHeader(BMPImage *image, int imgH, int imgW) {
    /* bitmapFileHeader */
    image->header.bfType = 0x4d42;
    image->header.bfReserved1 = 0;
    image->header.bfReserved2 = 0;
    image->header.bfOffsetBits = 54;
    /* bitmapInfoHeader */
    image->header.biSize = 40;
    image->header.biWidth = imgW;
    image->header.biHeight = imgH;
    image->header.biPlanes = 1;
    image->header.biBitPerPixel = 24;
    image->header.biCompression = 0;
    image->header.biImageSize = 0;
    image->header.biXPixPerMeter = 3780;
    image->header.biYPixPerMeter = 3780;
    image->header.biColorsUsed = 0;
    image->header.biColorsImportant = 0;

    /* This is also a part of bitmapFileHeader. */
    image->header.bfSize = image->header.biWidth * image->header.biHeight * 3 + image->header.bfOffsetBits;
}

/// @brief Read header of BMP.
/// @param fpIn File pointer used to open BMP file.
/// @param image Pointer variable point to instance of BMPImage.
void readBMPHeader(FILE *fpIn, BMPImage *image) {
    /* Ensure fpIn starting from the beginning of header. */
    fseek(fpIn, 0, SEEK_SET);  // (Optional)
    fread(&image->header, sizeof(image->header), 1, fpIn);
}

/// @brief Read data of BMP.
/// @param fpIn File pointer used to open BMP file.
/// @param image Pointer variable point to instance of BMPImage.
void readBMPData(FILE *fpIn, BMPImage *image) {
    /* Ensure fpIn starting from the beginning of data. */
    fseek(fpIn, image->header.bfOffsetBits, SEEK_SET);  // (Optional)
    /* Flipping image when fread. */
    for (int h = image->header.biHeight - 1; h >= 0; h--) {
        for (int w = 0; w < image->header.biWidth; w++) {
            fread(&image->pixel.B[h][w], sizeof(uint8_t), 1, fpIn);
            fread(&image->pixel.G[h][w], sizeof(uint8_t), 1, fpIn);
            fread(&image->pixel.R[h][w], sizeof(uint8_t), 1, fpIn);
        }
    }
}

/// @brief Read BMP file.
/// @param fn Filename of BMP.
/// @return A pointer to the struct (BMPImage).
BMPImage *imread(const char *fn) {
    /* Open BMP file. */
    FILE *fpIn = fopen(fn, "rb");  // fpIn is the file pointer for reading file.
    /* Check if file is open or not. */
    if (!fpIn) {
        fprintf(stderr, "Image read failed! (Failed to open file)\n");
        exit(1);
    }

    /* Allocate a instance of BMPImage and pointed by a pointer variable `image'. */
    BMPImage *image = malloc(sizeof(BMPImage));  // image store all of the info of BMP file.

    /* Read header of BMP. */
    readBMPHeader(fpIn, image);

    /* Allocate space to store image pixels info (2D array allocation). */
    image->pixel.R = (uint8_t **)alloc_2D_arr(sizeof(uint8_t), image->header.biHeight, image->header.biWidth);
    image->pixel.G = (uint8_t **)alloc_2D_arr(sizeof(uint8_t), image->header.biHeight, image->header.biWidth);
    image->pixel.B = (uint8_t **)alloc_2D_arr(sizeof(uint8_t), image->header.biHeight, image->header.biWidth);
    /* Read data of BMP. */
    readBMPData(fpIn, image);

    /* Close BMP file. */
    fclose(fpIn);

    /* Here we return a pointer of struct that store all info of BMP file. */
    return image;
}

/// @brief Write BMP file.
/// @param image Pointer variable point to instance of BMPImage.
/// @param fn Filename of BMP file you're going to write.
void imwrite(BMPImage *image, const char *fn) {
    /* Open BMP file. */
    FILE *fpIn = fopen(fn, "wb");  // fpIn is the file pointer for writing file.
    /* Check if file is open or not. */
    if (!fpIn) {
        fprintf(stderr, "Image write failed (Failed to open file)\n");
        exit(1);
    }

    // Write BMP file in sequence of BMP format.
    fwrite(&image->header, sizeof(image->header), 1, fpIn);
    // Flipping image again when fwrite().
    for (int h = image->header.biHeight - 1; h >= 0; h--) {
        for (int w = 0; w < image->header.biWidth; w++) {
            fwrite(&image->pixel.B[h][w], sizeof(uint8_t), 1, fpIn);
            fwrite(&image->pixel.G[h][w], sizeof(uint8_t), 1, fpIn);
            fwrite(&image->pixel.R[h][w], sizeof(uint8_t), 1, fpIn);
        }
    }

    // Close BMP file.
    fclose(fpIn);
}

/// @brief Free memory allocate in `imread()'.
/// @param image The address of pointer to instance of BMPImage.
void imCleanup(BMPImage *image) {
    /* Notice that each `imread()' need a corresponding `imCleanup()'. */
    free_2D_arr((void **)image->pixel.B, image->header.biHeight);
    free_2D_arr((void **)image->pixel.G, image->header.biHeight);
    free_2D_arr((void **)image->pixel.R, image->header.biHeight);
    free(image);
}

/// @brief YCbCr -> RGB
void YCbCrToRGB(YCbCr *ycbcr, BMPImage *image) {
    image->pixel.R = (uint8_t **)alloc_2D_arr(sizeof(uint8_t), image->header.biHeight, image->header.biWidth);
    image->pixel.G = (uint8_t **)alloc_2D_arr(sizeof(uint8_t), image->header.biHeight, image->header.biWidth);
    image->pixel.B = (uint8_t **)alloc_2D_arr(sizeof(uint8_t), image->header.biHeight, image->header.biWidth);
    for (int h = 0; h < image->header.biHeight; h++) {
        for (int w = 0; w < image->header.biWidth; w++) {
            image->pixel.R[h][w] = round(max(0.0, min(255.0, ycbcr->Y[h][w] + 1.402 * (ycbcr->Cr[h][w] - 128))));
            image->pixel.G[h][w] = round(max(0.0, min(255.0, ycbcr->Y[h][w] - 0.344136 * (ycbcr->Cb[h][w] - 128) - 0.714136 * (ycbcr->Cr[h][w] - 128))));
            image->pixel.B[h][w] = round(max(0.0, min(255.0, ycbcr->Y[h][w] + 1.772 * (ycbcr->Cb[h][w] - 128))));
        }
    }
}

/// @brief Generate 64 basis-vector of DCT.
/// @param basis_vector Array stores 64 basis vectors where each size is 8x8 (pixel).
float ****basisGenerator(void) {
    float ****basis_vector = (float ****)alloc_4D_arr(sizeof(float), H, W, H, W);
    /**
     * Each time of for loop will create one kinds of basis-vector array.
     * Totally will create 64 types of basis-vector array.
     */
    for (int u = 0; u < H; u++) {
        for (int v = 0; v < W; v++) {
            /**
             * At the end, `basis_vector' will store 64 basis vectors where each size is 8x8 (pixel).
             * Folloing for loop calculate a 8x8 image pixel info.
             */
            for (int r = 0; r < H; r++) {
                for (int c = 0; c < W; c++) {
                    basis_vector[u][v][r][c] = cos(M_PI * u * (2 * r + 1) / 2 / H) * cos(M_PI * v * (2 * c + 1) / 2 / W);
                }
            }
        }
    }
    return basis_vector;
}

/// @brief Set `beta' for DCT/IDCT.
/// @param row 8.
/// @param col 1.
/// @return 2D array `beta', for DCT formula.
float **setBeta(int row, int col) {
    float **beta = (float **)alloc_2D_arr(sizeof(float), row, col);

    // Set values in `beta' according to formula of DCT.
    beta[0][0] = 1 / sqrt(2);
    for (int i = 1; i < row; i++) {
        beta[i][0] = 1;
    }

    return beta;
}

/// @brief qF -> F.
/// @note Apply dot product.
/// @param Q Quantization table.
float ****dotProduct(int16_t ****qF, int16_t Q[8][8], int M, int N) {
    float ****F = (float ****)alloc_4D_arr(sizeof(float), M, N, H, W);
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            // Take each 8x8 and `F_q = F .* Q'.
            for (int u = 0; u < H; u++) {
                for (int v = 0; v < W; v++) {
                    F[m][n][u][v] = (float)(qF[m][n][u][v] * Q[u][v]);
                }
            }
        }
    }
    return F;
}

/// @brief F + eF -> resF
/// @note Find reconstruct F by adding error back.
void findResF(float ****eF, float ****F, int M, int N) {
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            // Take each 8x8 and `F = F + eF'.
            for (int u = 0; u < H; u++) {
                for (int v = 0; v < W; v++) {
                    F[m][n][u][v] += eF[m][n][u][v];
                }
            }
        }
    }
}

void findSQNR(uint8_t **pixel, uint8_t **resPixel, int imgH, int imgW) {
    static int cnt = 0;
    char type[3][5] = {"R", "G", "B"};
    float SQNR = 0, p = 0, p0 = 0;
    for (int i = 0; i < imgH; i++) {
        for (int j = 0; j < imgW; j++) {
            p += pow(pixel[i][j], 2);
            p0 += pow(pixel[i][j] - resPixel[i][j], 2);
        }
    }
    p /= imgH * imgW;
    p0 /= imgH * imgW;
    SQNR = 10 * log10(p / p0);
    printf("%s: %.3f\n", type[cnt++], SQNR);
}

/// @brief F -> f.
/// @note Calculate IDCT for 8x8 pixel points.
float **IDCT(float ****F, float **beta, float ****basis_vector, int M, int N, int imgH, int imgW) {
    float **f = (float **)alloc_2D_arr(sizeof(float), imgH, imgW);
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            // Calculate IDCT of a 8x8 block.
            for (int r = 0; r < H; r++) {
                for (int c = 0; c < W; c++) {
                    // Calculate IDCT of one pixel.
                    float tmp = 0;
                    for (int u = 0; u < H; u++) {
                        for (int v = 0; v < W; v++) {
                            tmp += beta[u][0] * beta[v][0] * F[m][n][u][v] * basis_vector[u][v][r][c];
                        }
                    }
                    tmp *= 2 / sqrt(H * W);
                    f[r + m * H][c + n * W] = tmp + 128;
                }
            }
        }
    }
    return f;
}

/// @brief DPCM -> qF_zz.
/// @note `DPCM' is a 1D array.
void unDPCM(int8_t *DPCM, int16_t ***qF_zz, int M, int N) {
    // 1D->2D conversion.
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            qF_zz[m][n][0] = DPCM[n + m * N];
        }
    }
    for (int m = 1; m < M; m++) {
        qF_zz[m][0][0] = qF_zz[m - 1][0][0] + qF_zz[m][0][0];
    }
    for (int m = 0; m < M; m++) {
        for (int n = 1; n < N; n++) {
            qF_zz[m][n][0] = qF_zz[m][n - 1][0] + qF_zz[m][n][0];
        }
    }
}

/// @brief DPCM -> qF_zz.
/// @note `DPCM' is a 1D array.
void unDPCMAll(int16_t ***qF_zz, int M, int N) {
    for (int m = 1; m < M; m++) {
        qF_zz[m][0][0] = qF_zz[m - 1][0][0] + qF_zz[m][0][0];
    }
    for (int m = 0; m < M; m++) {
        for (int n = 1; n < N; n++) {
            qF_zz[m][n][0] = qF_zz[m][n - 1][0] + qF_zz[m][n][0];
        }
    }
}

/// @brief RLE -> qF_zz.
/// @note `RLE' is a 1D array, for AC value only.
int16_t ***unRLE(int8_t *RLE, int M, int N) {
    int16_t ***qF_zz = (int16_t ***)alloc_3D_arr(sizeof(int16_t), M, N, H * W);
    int t = 0;
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            int8_t tmp[128] = {0};
            int len = 0;
            while (1) {
                if (RLE[t] == 0 && RLE[t + 1] == 0) {
                    t += 2;
                    break;
                } else if (RLE[t] == 0 && RLE[t + 1] != 0) {
                    tmp[len++] = RLE[t + 1];
                } else {
                    for (int i = 0; i < RLE[t]; i++) {
                        tmp[len++] = 0;
                    }
                    tmp[len++] = RLE[t + 1];
                }
                t += 2;
            }
            for (int i = 1; i < len + 1; i++) {
                qF_zz[m][n][i] = tmp[i - 1];
            }
        }
    }
    return qF_zz;
}

/// @brief RLE -> qF_zz.
/// @note `RLE' is a 1D array, compute an entire MCU.
int16_t ***unRLEAll(int8_t *RLE, int M, int N) {
    int16_t ***qF_zz = (int16_t ***)alloc_3D_arr(sizeof(int16_t), M, N, H * W);
    int t = 0;
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            int8_t tmp[128] = {0};
            int len = 0;
            while (1) {
                if (RLE[t] == 0 && RLE[t + 1] == 0) {
                    t += 2;
                    break;
                } else if (RLE[t] == 0 && RLE[t + 1] != 0) {
                    tmp[len++] = RLE[t + 1];
                } else {
                    for (int i = 0; i < RLE[t]; i++) {
                        tmp[len++] = 0;
                    }
                    tmp[len++] = RLE[t + 1];
                }
                t += 2;
            }
            for (int i = 0; i < len; i++) {
                qF_zz[m][n][i] = tmp[i];
            }
        }
    }
    return qF_zz;
}

/// @brief qF_zz -> qF.
/// @note For each MCU, apply un-zigzag.
int16_t ****unzigzag(int16_t ***qF_zz, int M, int N) {
    int16_t ****qF = (int16_t ****)alloc_4D_arr(sizeof(int16_t), M, N, H, W);
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            // A MCU (8x8 block).
            for (int u = 0; u < H; u++) {
                for (int v = 0; v < W; v++) {
                    qF[m][n][u][v] = qF_zz[m][n][ZZTable[u][v]];
                }
            }
        }
    }
    return qF;
}

int16_t ****readRAW4D_int16(const char *fn, int dim4, int dim3, int dim2, int dim1) {
    int16_t ****arr = (int16_t ****)alloc_4D_arr(sizeof(int16_t), dim4, dim3, dim2, dim1);
    FILE *fpIn = fopen(fn, "rb");
    for (int i = 0; i < dim4; i++) {
        for (int j = 0; j < dim3; j++) {
            for (int k = 0; k < dim2; k++) {
                for (int l = 0; l < dim1; l++) {
                    fread(&arr[i][j][k][l], sizeof(int16_t), 1, fpIn);
                }
            }
        }
    }
    fclose(fpIn);
    return arr;
}

float ****readRAW4D_float(const char *fn, int dim4, int dim3, int dim2, int dim1) {
    float ****arr = (float ****)alloc_4D_arr(sizeof(float), dim4, dim3, dim2, dim1);
    FILE *fpIn = fopen(fn, "rb");
    for (int i = 0; i < dim4; i++) {
        for (int j = 0; j < dim3; j++) {
            for (int k = 0; k < dim2; k++) {
                for (int l = 0; l < dim1; l++) {
                    fread(&arr[i][j][k][l], sizeof(float), 1, fpIn);
                }
            }
        }
    }
    fclose(fpIn);
    return arr;
}

void readRAW2D_float(const char *fn, float **arr, int dim2, int dim1) {
    FILE *fpIn = fopen(fn, "rb");
    for (int i = 0; i < dim2; i++) {
        for (int j = 0; j < dim1; j++) {
            fread(&arr[i][j], sizeof(float), 1, fpIn);
        }
    }
    fclose(fpIn);
}

void readQtTable(const char *fn, int16_t arr[8][8], int dim2, int dim1) {
    FILE *fpIn = fopen(fn, "r");
    for (int i = 0; i < dim2; i++) {
        for (int j = 0; j < dim1; j++) {
            fscanf(fpIn, "%hd", &arr[i][j]);
        }
    }
}

uint8_t **readTxt2D_uint8(const char *fn, int dim2, int dim1) {
    uint8_t **arr = (uint8_t **)alloc_2D_arr(sizeof(uint8_t), dim2, dim1);
    FILE *fpIn = fopen(fn, "r");
    for (int i = 0; i < dim2; i++) {
        for (int j = 0; j < dim1; j++) {
            fscanf(fpIn, "%hhu", &arr[i][j]);
        }
    }
    fclose(fpIn);
    return arr;
}

void readDim(const char *fn, int *imgH, int *imgW) {
    FILE *fpIn = fopen(fn, "r");
    fscanf(fpIn, "H: %d\n", imgH);
    fscanf(fpIn, "W: %d\n", imgW);
    fclose(fpIn);
}

void readASCIIDim(const char *fn, int *imgH, int *imgW) {
    FILE *fpIn = fopen(fn, "r");
    fscanf(fpIn, "H: %d W: %d\n", imgH, imgW);
    fclose(fpIn);
}

void readASCIIHeader(const char *fn, int32_t *len_Y, int32_t *len_Cb, int32_t *len_Cr, int M, int N) {
    FILE *fpIn = fopen(fn, "r");
    int tmp1 = 0, tmp2 = 0;
    fscanf(fpIn, "H: %d W: %d\n", &tmp1, &tmp2);
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            fscanf(fpIn, "(%d,%d, Y)", &tmp1, &tmp2);
            while (fscanf(fpIn, " %d %d", &tmp1, &tmp2) == 2) {
                *len_Y += 2;
                if (tmp1 == 0 && tmp2 == 0) {
                    fscanf(fpIn, "\n");
                    break;
                }
            }
            fscanf(fpIn, "(%d,%d, Cb)", &tmp1, &tmp2);
            while (fscanf(fpIn, " %d %d", &tmp1, &tmp2) == 2) {
                *len_Cb += 2;
                if (tmp1 == 0 && tmp2 == 0) {
                    fscanf(fpIn, "\n");
                    break;
                }
            }
            fscanf(fpIn, "(%d,%d, Cr)", &tmp1, &tmp2);
            while (fscanf(fpIn, " %d %d", &tmp1, &tmp2) == 2) {
                *len_Cr += 2;
                if (tmp1 == 0 && tmp2 == 0) {
                    fscanf(fpIn, "\n");
                    break;
                }
            }
        }
    }
    fclose(fpIn);
}

void readASCII(const char *fn, int8_t *Y, int8_t *Cb, int8_t *Cr, int M, int N) {
    FILE *fpIn = fopen(fn, "r");
    int tmp1 = 0, tmp2 = 0;
    int len1 = 0, len2 = 0, len3 = 0;
    fscanf(fpIn, "H: %d W: %d\n", &tmp1, &tmp2);
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            fscanf(fpIn, "(%d,%d, Y)", &tmp1, &tmp2);
            while (fscanf(fpIn, " %hhd %hhd", &Y[len1], &Y[len1 + 1]) == 2) {
                if (Y[len1] == 0 && Y[len1 + 1] == 0) {
                    len1 += 2;
                    fscanf(fpIn, "\n");
                    break;
                }
                len1 += 2;
            }
            fscanf(fpIn, "(%d,%d, Cb)", &tmp1, &tmp2);
            while (fscanf(fpIn, " %hhd %hhd", &Cb[len2], &Cb[len2 + 1]) == 2) {
                if (Cb[len2] == 0 && Cb[len2 + 1] == 0) {
                    len2 += 2;
                    fscanf(fpIn, "\n");
                    break;
                }
                len2 += 2;
            }
            fscanf(fpIn, "(%d,%d, Cr)", &tmp1, &tmp2);
            while (fscanf(fpIn, " %hhd %hhd", &Cr[len3], &Cr[len3 + 1]) == 2) {
                if (Cr[len3] == 0 && Cr[len3 + 1] == 0) {
                    len3 += 2;
                    fscanf(fpIn, "\n");
                    break;
                }
                len3 += 2;
            }
        }
    }

    fclose(fpIn);
}

void readBinaryDim(const char *fn, int32_t *imgH, int32_t *imgW) {
    FILE *fpIn = fopen(fn, "rb");
    fread(imgH, sizeof(int32_t), 1, fpIn);
    fread(imgW, sizeof(int32_t), 1, fpIn);
    fclose(fpIn);
}

void readBinaryHeader(const char *fn, int32_t *len_Y, int32_t *len_Cb, int32_t *len_Cr) {
    FILE *fpIn = fopen(fn, "rb");
    fseek(fpIn, 8, SEEK_SET);
    fread(len_Y, sizeof(int32_t), 1, fpIn);
    fread(len_Cb, sizeof(int32_t), 1, fpIn);
    fread(len_Cr, sizeof(int32_t), 1, fpIn);
    fclose(fpIn);
}

void readBinary(const char *fn, int8_t *Y, int8_t *Cb, int8_t *Cr, int32_t len_Y, int32_t len_Cb, int32_t len_Cr) {
    FILE *fpIn = fopen(fn, "rb");
    fseek(fpIn, 20, SEEK_SET);
    for (int i = 0; i < len_Y; i++) {
        fread(&Y[i], sizeof(int8_t), 1, fpIn);
    }
    for (int i = 0; i < len_Cb; i++) {
        fread(&Cb[i], sizeof(int8_t), 1, fpIn);
    }
    for (int i = 0; i < len_Cr; i++) {
        fread(&Cr[i], sizeof(int8_t), 1, fpIn);
    }

    fclose(fpIn);
}

/// @brief Traverse Huffman tree.
void HTreeTraversal(Node *root, int arr[], int top, HuffTable *HTable, int symbol_cnt) {
    static int cnt = 0;
    if (root->lchild) {
        arr[top] = 0;
        HTreeTraversal(root->lchild, arr, top + 1, HTable, symbol_cnt);
    }
    if (root->rchild) {
        arr[top] = 1;
        HTreeTraversal(root->rchild, arr, top + 1, HTable, symbol_cnt);
    }
    if (root->lchild == NULL && root->rchild == NULL) {
        // printf("%6d:%6d | ", root->symbol, root->freq);
        HTable[cnt].symbol = root->symbol;

        /* Print the array. */
        HTable[cnt].HCode = malloc(sizeof(int) * top);
        for (int i = 0; i < top; i++) {
            // printf("%d", arr[i]);
            HTable[cnt].HCode[i] = arr[i];
        }
        // printf("\n");
        HTable[cnt].len = top;

        cnt++;
        if (cnt == symbol_cnt)
            cnt = 0;
    }
}

Node *readHTable(char *fn, const char *type) {
    char filename[100] = {0};
    char *token = strtok(fn, ".");
    sprintf(filename, "%s_%s.txt", token, type);
    FILE *fpIn = fopen(filename, "r");
    fscanf(fpIn, "Symbol:  freq | Huffman code\n");
    char buffer[1000] = {0};
    /**
     * Create Python like dict in C, to calculate
     * the occurance times of value in DPCM1D.
     */
    Node *forest = calloc(sizeof(Node), 255);  // Approx. size
    int symbol_cnt = 0;  // Length of forest of arr.
    while (fgets(buffer, 1000, fpIn) != NULL) {
        /* extract first token and second token */
        char *token1 = strtok(buffer, " :");
        char *token2 = strtok(NULL, " :");
        /* store the firstToken (which is the symbol) to the array */
        forest[symbol_cnt].symbol = atoi(token1);
        /* store the secondToken (which is the frequency) to the array */
        forest[symbol_cnt].freq = atoi(token2);
        symbol_cnt++;
    }
    fclose(fpIn);

    /* Keep track of length of forest, and point to the end of it. */
    int top = symbol_cnt;  // Keep track at the end of the `forest'. (like top of stack)
    Node *rootNode;        // Root of Huffman tree.
    while (1) {
        qsort(forest, top, sizeof(Node), cmp);

        top--;  // pop
        Node *ptr1 = newNode(forest[top].symbol, forest[top].freq, forest[top].lchild, forest[top].rchild);
        top--;  // pop
        Node *ptr2 = newNode(forest[top].symbol, forest[top].freq, forest[top].lchild, forest[top].rchild);

        rootNode = newNode(1000, ptr1->freq + ptr2->freq, ptr2, ptr1);  // Intermediate product.
        forest[top].symbol = rootNode->symbol;
        forest[top].freq = rootNode->freq;
        forest[top].lchild = rootNode->lchild;
        forest[top].rchild = rootNode->rchild;
        top++;         // push
        if (top == 1)  // Only one element left in the stack.
            break;
    }

    /* `rootNode' is the root of Huffman tree. */
    int arrH[100], depth = 0, cnt = 0;
    HuffTable *hTable = malloc(sizeof(HuffTable) * symbol_cnt);
    /* Store transform pair in hTable. */
    // printf("Symbol:  freq | Huffman code\n");
    HTreeTraversal(rootNode, arrH, depth, hTable, symbol_cnt);
    return rootNode;
}

void readAHHeader(FILE *fpIn, int *Hlen_DC_Y, int *Hlen_DC_Cb, int *Hlen_DC_Cr, int *Hlen_AC_Y, int *Hlen_AC_Cb, int *Hlen_AC_Cr, int *lenDC, int *lenAC_Y, int *lenAC_Cb, int *lenAC_Cr) {
    int tmp;
    fscanf(fpIn, "H: %d W: %d\n", &tmp, &tmp);
    fscanf(fpIn, "DC_Y:%d DecodeLen:%d\nDC_Cb:%d DecodeLen:%d\nDC_Cr:%d DecodeLen:%d\n", Hlen_DC_Y, lenDC, Hlen_DC_Cb, lenDC, Hlen_DC_Cr, lenDC);
    fscanf(fpIn, "AC_Y:%d DecodeLen:%d\nAC_Cb:%d DecodeLen:%d\nAC_Cr:%d DecodeLen:%d\n", Hlen_AC_Y, lenAC_Y, Hlen_AC_Cb, lenAC_Cb, Hlen_AC_Cr, lenAC_Cr);
}

int8_t *readAHCode(FILE *fpIn, int Hlen, Node *root, int len) {  // len of H code
    int8_t *arr = malloc(sizeof(int8_t) * len);
    int num, outLen = 0;
    Node *curr = root;
    for (int i = 0; i < Hlen; i++) {
        fscanf(fpIn, "%d", &num);
        if (num == 0)
            curr = curr->lchild;
        else
            curr = curr->rchild;

        /* reached leaf node */
        if (curr->lchild == NULL && curr->rchild == NULL) {
            arr[outLen++] = curr->symbol;
            curr = root;
        }
    }
    return arr;
}

void readBHHeader(FILE *fpIn, int *Hlen_DC_Y, int *Hlen_DC_Cb, int *Hlen_DC_Cr, int *Hlen_AC_Y, int *Hlen_AC_Cb, int *Hlen_AC_Cr, int *lenDC, int *lenAC_Y, int *lenAC_Cb, int *lenAC_Cr) {
    fseek(fpIn, 8, SEEK_SET);
    fread(Hlen_DC_Y, sizeof(int32_t), 1, fpIn);
    fread(lenDC, sizeof(int32_t), 1, fpIn);
    fread(Hlen_DC_Cb, sizeof(int32_t), 1, fpIn);
    fread(lenDC, sizeof(int32_t), 1, fpIn);
    fread(Hlen_DC_Cr, sizeof(int32_t), 1, fpIn);
    fread(lenDC, sizeof(int32_t), 1, fpIn);
    fread(Hlen_AC_Y, sizeof(int32_t), 1, fpIn);
    fread(lenAC_Y, sizeof(int32_t), 1, fpIn);
    fread(Hlen_AC_Cb, sizeof(int32_t), 1, fpIn);
    fread(lenAC_Cb, sizeof(int32_t), 1, fpIn);
    fread(Hlen_AC_Cr, sizeof(int32_t), 1, fpIn);
    fread(lenAC_Cr, sizeof(int32_t), 1, fpIn);
}

int8_t *readBHCode(FILE *fpIn, int binLen, Node *root, int len) {
    int decLen = binLen / 8;
    int extra = binLen % 8;
    uint8_t *binArr = malloc(sizeof(uint8_t) * binLen);
    /* Decimal to Binary conversion */
    uint8_t buffer = 0;
    for (int b = 0; b < decLen; b++) {
        fread(&buffer, sizeof(uint8_t), 1, fpIn);
        for (int i = 7; i >= 0; i--) {
            binArr[7 - i + b * 8] = 1 & (buffer >> i);
        }
    }
    if (extra != 0) {
        fread(&buffer, sizeof(uint8_t), 1, fpIn);
        for (int i = extra - 1; i >= 0; i--) {
            binArr[decLen * 8 + extra - 1 - i] = 1 & (buffer >> i);
        }
    }

    int8_t *arr = malloc(sizeof(int8_t) * len);
    /* Huffman decode */
    int outLen = 0;
    Node *curr = root;
    for (int i = 0; i < binLen; i++) {
        if (binArr[i] == 0)
            curr = curr->lchild;
        else
            curr = curr->rchild;

        /* reached leaf node */
        if (curr->lchild == NULL && curr->rchild == NULL) {
            arr[outLen++] = curr->symbol;
            curr = root;
        }
    }
    return arr;
}

void function0(const char *fn, const char *argv3, const char *argv4, const char *argv5, const char *argv6) {
    /* Get Height and Width of input image. */
    int imgH, imgW;
    readDim(argv6, &imgH, &imgW);
    /* Declaration of required variables. */
    const int M = imgH / H;  // 504 in this case.
    const int N = imgW / W;  // 378 in this case.

    /* Create struct instance of `BMPImage'. */
    BMPImage *image = malloc(sizeof(BMPImage));
    /* Set header of output image. */
    setBMPHeader(image, imgH, imgW);

    /* Read `R/G/B.txt' */
    image->pixel.R = readTxt2D_uint8(argv3, imgH, imgW);
    image->pixel.G = readTxt2D_uint8(argv4, imgH, imgW);
    image->pixel.B = readTxt2D_uint8(argv5, imgH, imgW);

    /* Write the reconstructed BMP */
    imwrite(image, fn);

    /* free memory allocation */
    imCleanup(image);
}

void function1a(const char *fn, const char *argv3, const char *argv4, const char *argv5, const char *argv6, const char *argv7, const char *argv8, const char *argv9, const char *argv10) {
    /* Get Height and Width of input image. */
    int imgH, imgW;
    readDim(argv7, &imgH, &imgW);
    /* Declaration of required variables. */
    const int M = imgH / H;  // 504 in this case.
    const int N = imgW / W;  // 378 in this case.
    /* Create struct instance of `BMPImage'. */
    BMPImage *image = malloc(sizeof(BMPImage));
    /* Set header of output image. */
    setBMPHeader(image, imgH, imgW);

    /* Read quantization table */
    readQtTable(argv4, Qt_luminance, H, W);
    readQtTable(argv5, Qt_chrominance, H, W);
    readQtTable(argv6, Qt_chrominance, H, W);

    /* Read qF */
    int16_t ****qF_Y = readRAW4D_int16(argv8, M, N, H, W);
    int16_t ****qF_Cb = readRAW4D_int16(argv9, M, N, H, W);
    int16_t ****qF_Cr = readRAW4D_int16(argv10, M, N, H, W);

    /* Unquantization */
    /* qF -> F */
    float ****F_Y = dotProduct(qF_Y, Qt_luminance, M, N);
    float ****F_Cb = dotProduct(qF_Cb, Qt_chrominance, M, N);
    float ****F_Cr = dotProduct(qF_Cr, Qt_chrominance, M, N);

    /* 2D-IDCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* F -> f */
    YCbCr ycbcr;
    ycbcr.Y = IDCT(F_Y, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cb = IDCT(F_Cb, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cr = IDCT(F_Cr, beta, basis_vector, M, N, imgH, imgW);

    /* YCbCr -> RGB */
    YCbCrToRGB(&ycbcr, image);

    /* Write the reconstructed (quantized) BMP */
    imwrite(image, fn);

    /* Read original image */
    BMPImage *OrgImg = imread(argv3);
    /* Find SQNR of R, G, B. */
    findSQNR(OrgImg->pixel.R, image->pixel.R, imgH, imgW);
    findSQNR(OrgImg->pixel.G, image->pixel.G, imgH, imgW);
    findSQNR(OrgImg->pixel.B, image->pixel.B, imgH, imgW);

    /* free memory allocation */
    imCleanup(OrgImg);
    free_2D_arr((void **)ycbcr.Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cr, image->header.biHeight);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    imCleanup(image);
}

void function1b(const char *fn, const char *argv3, const char *argv4, const char *argv5, const char *argv6, const char *argv7, const char *argv8, const char *argv9, const char *argv10, const char *argv11, const char *argv12) {
    /* Get Height and Width of input image. */
    int imgH, imgW;
    readDim(argv6, &imgH, &imgW);
    /* Declaration of required variables. */
    const int M = imgH / H;  // 504 in this case.
    const int N = imgW / W;  // 378 in this case.
    /* Create struct instance of `BMPImage'. */
    BMPImage *image = malloc(sizeof(BMPImage));
    /* Set header of output image. */
    setBMPHeader(image, imgH, imgW);

    /* Read quantization table */
    readQtTable(argv3, Qt_luminance, H, W);
    readQtTable(argv4, Qt_chrominance, H, W);
    readQtTable(argv5, Qt_chrominance, H, W);

    /* Read qF */
    int16_t ****qF_Y = readRAW4D_int16(argv7, M, N, H, W);
    int16_t ****qF_Cb = readRAW4D_int16(argv8, M, N, H, W);
    int16_t ****qF_Cr = readRAW4D_int16(argv9, M, N, H, W);

    /* Unquantization */
    /* qF -> F */
    float ****F_Y = dotProduct(qF_Y, Qt_luminance, M, N);
    float ****F_Cb = dotProduct(qF_Cb, Qt_chrominance, M, N);
    float ****F_Cr = dotProduct(qF_Cr, Qt_chrominance, M, N);

    /* Read eF */
    float ****eF_Y = readRAW4D_float(argv10, M, N, H, W);
    float ****eF_Cb = readRAW4D_float(argv11, M, N, H, W);
    float ****eF_Cr = readRAW4D_float(argv12, M, N, H, W);

    /* Reconstruct F*/
    findResF(eF_Y, F_Y, M, N);
    findResF(eF_Cb, F_Cb, M, N);
    findResF(eF_Cr, F_Cr, M, N);

    /* 2D-IDCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* F -> f */
    YCbCr ycbcr;
    ycbcr.Y = IDCT(F_Y, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cb = IDCT(F_Cb, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cr = IDCT(F_Cr, beta, basis_vector, M, N, imgH, imgW);

    /* YCbCr -> RGB */
    YCbCrToRGB(&ycbcr, image);

    /* Write the reconstructed BMP */
    imwrite(image, fn);

    /* free memory allocation */
    free_2D_arr((void **)ycbcr.Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cr, image->header.biHeight);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_4D_arr((void ****)eF_Y, M, N, H);
    free_4D_arr((void ****)eF_Cb, M, N, H);
    free_4D_arr((void ****)eF_Cr, M, N, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    imCleanup(image);
}

void function2a(const char *fn, const char *argv4) {
    /* Get Height and Width of input image. */
    int imgH, imgW;
    readASCIIDim(argv4, &imgH, &imgW);
    /* Declaration of required variables. */
    const int M = imgH / H;  // 504 in this case.
    const int N = imgW / W;  // 378 in this case.
    /* Create struct instance of `BMPImage'. */
    BMPImage *image = malloc(sizeof(BMPImage));
    /* Set header of output image. */
    setBMPHeader(image, imgH, imgW);

    /* Read RLE ASCII */
    int8_t *RLE_Y, *RLE_Cb, *RLE_Cr;
    int32_t len_Y = 0, len_Cb = 0, len_Cr = 0;
    readASCIIHeader(argv4, &len_Y, &len_Cb, &len_Cr, M, N);
    RLE_Y = calloc(sizeof(int8_t), len_Y);
    RLE_Cb = calloc(sizeof(int8_t), len_Cb);
    RLE_Cr = calloc(sizeof(int8_t), len_Cr);
    readASCII(argv4, RLE_Y, RLE_Cb, RLE_Cr, M, N);

    /* Un-RLE */
    /* RLE -> qF_zz*/
    int16_t ***qF_zz_Y = unRLEAll(RLE_Y, M, N);
    int16_t ***qF_zz_Cb = unRLEAll(RLE_Cb, M, N);
    int16_t ***qF_zz_Cr = unRLEAll(RLE_Cr, M, N);

    /* Un-DPCM */
    /* DPCM -> qF_zz*/
    unDPCMAll(qF_zz_Y, M, N);
    unDPCMAll(qF_zz_Cb, M, N);
    unDPCMAll(qF_zz_Cr, M, N);

    /* Un-Zig-Zag */
    /* qF_zz -> qF */
    int16_t ****qF_Y = unzigzag(qF_zz_Y, M, N);
    int16_t ****qF_Cb = unzigzag(qF_zz_Cb, M, N);
    int16_t ****qF_Cr = unzigzag(qF_zz_Cr, M, N);

    /* Unquantization */
    /* qF -> F */
    float ****F_Y = dotProduct(qF_Y, Qt_luminance, M, N);
    float ****F_Cb = dotProduct(qF_Cb, Qt_chrominance, M, N);
    float ****F_Cr = dotProduct(qF_Cr, Qt_chrominance, M, N);

    /* 2D-IDCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* F -> f */
    YCbCr ycbcr;
    ycbcr.Y = IDCT(F_Y, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cb = IDCT(F_Cb, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cr = IDCT(F_Cr, beta, basis_vector, M, N, imgH, imgW);

    /* YCbCr -> RGB */
    YCbCrToRGB(&ycbcr, image);

    /* Write the reconstructed (quantized) BMP */
    imwrite(image, fn);

    /* free memory allocation */
    free_2D_arr((void **)ycbcr.Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cr, image->header.biHeight);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    free_3D_arr((void ***)qF_zz_Y, M, N);
    free_3D_arr((void ***)qF_zz_Cb, M, N);
    free_3D_arr((void ***)qF_zz_Cr, M, N);
    free(RLE_Y), free(RLE_Cb), free(RLE_Cr);
    imCleanup(image);
}

void function2b(const char *fn, const char *argv4) {
    /* Get Height and Width of input image. */
    int imgH, imgW;
    readBinaryDim(argv4, &imgH, &imgW);
    /* Declaration of required variables. */
    const int M = imgH / H;  // 504 in this case.
    const int N = imgW / W;  // 378 in this case.
    /* Create struct instance of `BMPImage'. */
    BMPImage *image = malloc(sizeof(BMPImage));
    /* Set header of output image. */
    setBMPHeader(image, imgH, imgW);

    /* Read RLE Binary */
    int8_t *RLE_Y, *RLE_Cb, *RLE_Cr;
    int32_t len_Y = 0, len_Cb = 0, len_Cr = 0;
    readBinaryHeader(argv4, &len_Y, &len_Cb, &len_Cr);
    RLE_Y = calloc(sizeof(int8_t), len_Y);
    RLE_Cb = calloc(sizeof(int8_t), len_Cb);
    RLE_Cr = calloc(sizeof(int8_t), len_Cr);
    readBinary(argv4, RLE_Y, RLE_Cb, RLE_Cr, len_Y, len_Cb, len_Cr);

    /* Un-RLE */
    /* RLE -> qF_zz*/
    int16_t ***qF_zz_Y = unRLEAll(RLE_Y, M, N);
    int16_t ***qF_zz_Cb = unRLEAll(RLE_Cb, M, N);
    int16_t ***qF_zz_Cr = unRLEAll(RLE_Cr, M, N);

    /* Un-DPCM */
    /* DPCM -> qF_zz*/
    unDPCMAll(qF_zz_Y, M, N);
    unDPCMAll(qF_zz_Cb, M, N);
    unDPCMAll(qF_zz_Cr, M, N);

    /* Un-Zig-Zag */
    /* qF_zz -> qF */
    int16_t ****qF_Y = unzigzag(qF_zz_Y, M, N);
    int16_t ****qF_Cb = unzigzag(qF_zz_Cb, M, N);
    int16_t ****qF_Cr = unzigzag(qF_zz_Cr, M, N);

    /* Unquantization */
    /* qF -> F */
    float ****F_Y = dotProduct(qF_Y, Qt_luminance, M, N);
    float ****F_Cb = dotProduct(qF_Cb, Qt_chrominance, M, N);
    float ****F_Cr = dotProduct(qF_Cr, Qt_chrominance, M, N);

    /* 2D-IDCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* F -> f */
    YCbCr ycbcr;
    ycbcr.Y = IDCT(F_Y, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cb = IDCT(F_Cb, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cr = IDCT(F_Cr, beta, basis_vector, M, N, imgH, imgW);

    /* YCbCr -> RGB */
    YCbCrToRGB(&ycbcr, image);

    /* Write the reconstructed (quantized) BMP */
    imwrite(image, fn);

    /* free memory allocation */
    free_2D_arr((void **)ycbcr.Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cr, image->header.biHeight);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    free_3D_arr((void ***)qF_zz_Y, M, N);
    free_3D_arr((void ***)qF_zz_Cb, M, N);
    free_3D_arr((void ***)qF_zz_Cr, M, N);
    free(RLE_Y), free(RLE_Cb), free(RLE_Cr);
    imCleanup(image);
}

void function3a(const char *fn, char *argv4, const char *argv5) {
    /* Get Height and Width of input image. */
    int imgH, imgW;
    readASCIIDim(argv5, &imgH, &imgW);
    /* Declaration of required variables. */
    const int M = imgH / H;  // 504 in this case.
    const int N = imgW / W;  // 378 in this case.
    /* Create struct instance of `BMPImage'. */
    BMPImage *image = malloc(sizeof(BMPImage));
    /* Set header of output image. */
    setBMPHeader(image, imgH, imgW);

    /* Read huffman codebook */
    Node *HTree_DC_Y = readHTable(argv4, "DC_Y");
    Node *HTree_DC_CbCr = readHTable(argv4, "DC_CbCr");
    Node *HTree_AC_Y = readHTable(argv4, "AC_Y");
    Node *HTree_AC_CbCr = readHTable(argv4, "AC_CbCr");

    // Length of Huffman code.
    int32_t Hlen_DC_Y, Hlen_DC_Cb, Hlen_DC_Cr, Hlen_AC_Y, Hlen_AC_Cb, Hlen_AC_Cr;
    // Length after decode.
    int32_t lenDC, lenAC_Y, lenAC_Cb, lenAC_Cr;

    /* Read Huffman code header */
    FILE *fpIn = fopen(argv5, "r");
    readAHHeader(fpIn, &Hlen_DC_Y, &Hlen_DC_Cb, &Hlen_DC_Cr, &Hlen_AC_Y, &Hlen_AC_Cb, &Hlen_AC_Cr, &lenDC, &lenAC_Y, &lenAC_Cb, &lenAC_Cr);

    /* Read ASCII huffman code and decode it. */
    int8_t *DC_Y = readAHCode(fpIn, Hlen_DC_Y, HTree_DC_Y, lenDC);
    int8_t *DC_Cb = readAHCode(fpIn, Hlen_DC_Cb, HTree_DC_CbCr, lenDC);
    int8_t *DC_Cr = readAHCode(fpIn, Hlen_DC_Cr, HTree_DC_CbCr, lenDC);
    int8_t *AC_Y = readAHCode(fpIn, Hlen_AC_Y, HTree_AC_Y, lenAC_Y);
    int8_t *AC_Cb = readAHCode(fpIn, Hlen_AC_Cb, HTree_AC_CbCr, lenAC_Cb);
    int8_t *AC_Cr = readAHCode(fpIn, Hlen_AC_Cr, HTree_AC_CbCr, lenAC_Cr);
    fclose(fpIn);

    /* Un-RLE */
    /* RLE -> qF_zz*/
    int16_t ***qF_zz_Y = unRLE(AC_Y, M, N);
    int16_t ***qF_zz_Cb = unRLE(AC_Cb, M, N);
    int16_t ***qF_zz_Cr = unRLE(AC_Cr, M, N);

    /* Un-DPCM */
    /* DPCM -> qF_zz*/
    unDPCM(DC_Y, qF_zz_Y, M, N);
    unDPCM(DC_Cb, qF_zz_Cb, M, N);
    unDPCM(DC_Cr, qF_zz_Cr, M, N);

    /* Un-Zig-Zag */
    /* qF_zz -> qF */
    int16_t ****qF_Y = unzigzag(qF_zz_Y, M, N);
    int16_t ****qF_Cb = unzigzag(qF_zz_Cb, M, N);
    int16_t ****qF_Cr = unzigzag(qF_zz_Cr, M, N);

    /* Unquantization */
    /* qF -> F */
    float ****F_Y = dotProduct(qF_Y, Qt_luminance, M, N);
    float ****F_Cb = dotProduct(qF_Cb, Qt_chrominance, M, N);
    float ****F_Cr = dotProduct(qF_Cr, Qt_chrominance, M, N);

    /* 2D-IDCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* F -> f */
    YCbCr ycbcr;
    ycbcr.Y = IDCT(F_Y, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cb = IDCT(F_Cb, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cr = IDCT(F_Cr, beta, basis_vector, M, N, imgH, imgW);

    /* YCbCr -> RGB */
    YCbCrToRGB(&ycbcr, image);

    /* Write the reconstructed (quantized) BMP */
    imwrite(image, fn);

    /* free memory allocation */
    free_2D_arr((void **)ycbcr.Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cr, image->header.biHeight);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    free_3D_arr((void ***)qF_zz_Y, M, N);
    free_3D_arr((void ***)qF_zz_Cb, M, N);
    free_3D_arr((void ***)qF_zz_Cr, M, N);
    free(DC_Y), free(DC_Cb), free(DC_Cr), free(AC_Y), free(AC_Cb), free(AC_Cr);
    imCleanup(image);
}

void function3b(const char *fn, char *argv4, const char *argv5) {
    /* Get Height and Width of input image. */
    int imgH, imgW;
    readBinaryDim(argv5, &imgH, &imgW);
    /* Declaration of required variables. */
    const int M = imgH / H;  // 504 in this case.
    const int N = imgW / W;  // 378 in this case.
    /* Create struct instance of `BMPImage'. */
    BMPImage *image = malloc(sizeof(BMPImage));
    /* Set header of output image. */
    setBMPHeader(image, imgH, imgW);

    /* Read huffman codebook */
    Node *HTree_DC_Y = readHTable(argv4, "DC_Y");
    Node *HTree_DC_CbCr = readHTable(argv4, "DC_CbCr");
    Node *HTree_AC_Y = readHTable(argv4, "AC_Y");
    Node *HTree_AC_CbCr = readHTable(argv4, "AC_CbCr");

    // Length of Huffman code.
    int32_t Hlen_DC_Y, Hlen_DC_Cb, Hlen_DC_Cr, Hlen_AC_Y, Hlen_AC_Cb, Hlen_AC_Cr;
    // Length after decode.
    int32_t lenDC, lenAC_Y, lenAC_Cb, lenAC_Cr;

    /* Read huffman code header */
    FILE *fpIn = fopen(argv5, "rb");
    readBHHeader(fpIn, &Hlen_DC_Y, &Hlen_DC_Cb, &Hlen_DC_Cr, &Hlen_AC_Y, &Hlen_AC_Cb, &Hlen_AC_Cr, &lenDC, &lenAC_Y, &lenAC_Cb, &lenAC_Cr);
    /**
     * Read Binary huffman code and decode it.
     * 1. Read binary code
     * 2. decompress
     * 3. huffman decode
     */
    int8_t *DC_Y = readBHCode(fpIn, Hlen_DC_Y, HTree_DC_Y, lenDC);
    int8_t *DC_Cb = readBHCode(fpIn, Hlen_DC_Cb, HTree_DC_CbCr, lenDC);
    int8_t *DC_Cr = readBHCode(fpIn, Hlen_DC_Cr, HTree_DC_CbCr, lenDC);
    int8_t *AC_Y = readBHCode(fpIn, Hlen_AC_Y, HTree_AC_Y, lenAC_Y);
    int8_t *AC_Cb = readBHCode(fpIn, Hlen_AC_Cb, HTree_AC_CbCr, lenAC_Cb);
    int8_t *AC_Cr = readBHCode(fpIn, Hlen_AC_Cr, HTree_AC_CbCr, lenAC_Cr);
    fclose(fpIn);

    /* Un-RLE */
    /* RLE -> qF_zz*/
    int16_t ***qF_zz_Y = unRLE(AC_Y, M, N);
    int16_t ***qF_zz_Cb = unRLE(AC_Cb, M, N);
    int16_t ***qF_zz_Cr = unRLE(AC_Cr, M, N);

    /* Un-DPCM */
    /* DPCM -> qF_zz*/
    unDPCM(DC_Y, qF_zz_Y, M, N);
    unDPCM(DC_Cb, qF_zz_Cb, M, N);
    unDPCM(DC_Cr, qF_zz_Cr, M, N);

    /* Un-Zig-Zag */
    /* qF_zz -> qF */
    int16_t ****qF_Y = unzigzag(qF_zz_Y, M, N);
    int16_t ****qF_Cb = unzigzag(qF_zz_Cb, M, N);
    int16_t ****qF_Cr = unzigzag(qF_zz_Cr, M, N);

    /* Unquantization */
    /* qF -> F */
    float ****F_Y = dotProduct(qF_Y, Qt_luminance, M, N);
    float ****F_Cb = dotProduct(qF_Cb, Qt_chrominance, M, N);
    float ****F_Cr = dotProduct(qF_Cr, Qt_chrominance, M, N);

    /* 2D-IDCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* F -> f */
    YCbCr ycbcr;
    ycbcr.Y = IDCT(F_Y, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cb = IDCT(F_Cb, beta, basis_vector, M, N, imgH, imgW);
    ycbcr.Cr = IDCT(F_Cr, beta, basis_vector, M, N, imgH, imgW);

    /* YCbCr -> RGB */
    YCbCrToRGB(&ycbcr, image);

    /* Write the reconstructed (quantized) BMP */
    imwrite(image, fn);

    /* free memory allocation */
    free_2D_arr((void **)ycbcr.Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr.Cr, image->header.biHeight);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    free_3D_arr((void ***)qF_zz_Y, M, N);
    free_3D_arr((void ***)qF_zz_Cb, M, N);
    free_3D_arr((void ***)qF_zz_Cr, M, N);
    free(DC_Y), free(DC_Cb), free(DC_Cr), free(AC_Y), free(AC_Cb), free(AC_Cr);
    imCleanup(image);
}

typedef enum {
    ST_INIT,
    ST_ARG1,
    ST_ARG2,
    ST_ARG_LEN,
    ST_FUNCTION_CALL,
    ST_ERROR,
    ST_END
} state;

int main(int argc, char *argv[]) {
    state current_state = ST_INIT;
    int error_flag;
    while (current_state != ST_END) {
        switch (current_state) {
            case ST_INIT:
                if (argc > 1)
                    current_state = ST_ARG1;
                else {
                    error_flag = current_state;
                    current_state = ST_ERROR;
                }
                break;
            case ST_ARG1:
                if (atoi(argv[1]) == 0 || atoi(argv[1]) == 1 || atoi(argv[1]) == 2 || atoi(argv[1]) == 3)
                    current_state = ST_ARG2;
                else {
                    error_flag = current_state;
                    current_state = ST_ERROR;
                }
                break;
            case ST_ARG2:
                if (argc > 2 && strstr(argv[2], ".bmp") != NULL) {
                    current_state = ST_ARG_LEN;
                } else {
                    error_flag = current_state;
                    current_state = ST_ERROR;
                }
                break;
            case ST_ARG_LEN:
                switch (atoi(argv[1])) {
                    case 0:
                        if (argc == 7)
                            current_state = ST_FUNCTION_CALL;
                        else {
                            error_flag = current_state;
                            current_state = ST_ERROR;
                        }
                        break;
                    case 1:
                        if (argc == 11 || argc == 13)
                            current_state = ST_FUNCTION_CALL;
                        else {
                            error_flag = current_state;
                            current_state = ST_ERROR;
                        }
                        break;
                    case 2:
                        if (argc == 5)
                            current_state = ST_FUNCTION_CALL;
                        else {
                            error_flag = current_state;
                            current_state = ST_ERROR;
                        }
                        break;
                    case 3:
                        if (argc == 6)
                            current_state = ST_FUNCTION_CALL;
                        else {
                            error_flag = current_state;
                            current_state = ST_ERROR;
                        }
                        break;
                }
                break;
            case ST_FUNCTION_CALL:
                switch (atoi(argv[1])) {
                    case 0:
                        function0(argv[2], argv[3], argv[4], argv[5], argv[6]);
                        current_state = ST_END;
                        break;
                    case 1:
                        if (argc == 11)
                            function1a(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10]);
                        else
                            function1b(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10], argv[11], argv[12]);

                        current_state = ST_END;
                        break;
                    case 2:
                        if (!strcmp(argv[3], "ascii"))  // 2 (a)
                            function2a(argv[2], argv[4]);
                        else  // 2 (b)
                            function2b(argv[2], argv[4]);
                        current_state = ST_END;
                        break;
                    case 3:
                        if (!strcmp(argv[3], "ascii"))  // 3 (a)
                            function3a(argv[2], argv[4], argv[5]);
                        else  // 3 (b)
                            function3b(argv[2], argv[4], argv[5]);
                        current_state = ST_END;
                        break;
                }
                break;
            case ST_ERROR:
                switch (error_flag) {
                    case ST_INIT:
                        fprintf(stderr, "Enter 0,1,2,3 to choose using mode.\n");
                        current_state = ST_END;
                        break;
                    case ST_ARG1:
                        fprintf(stderr, "Wrong argument 1 (Should be 0,1,2,3).\n");
                        current_state = ST_END;
                        break;
                    case ST_ARG2:
                        fprintf(stderr, "Enter a .bmp file as argument 2.\n");
                        current_state = ST_END;
                        break;
                    case ST_ARG_LEN:
                        fprintf(stderr, "Wrong argument length (Need more arguments).\n");
                        current_state = ST_END;
                        break;
                }
        }
    }
    return 0;
}