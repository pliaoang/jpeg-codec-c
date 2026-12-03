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
const int16_t Qt_luminance[8][8] = {
    {16, 11, 10, 16, 24, 40, 51, 61},
    {12, 12, 14, 19, 26, 58, 60, 55},
    {14, 13, 16, 24, 40, 57, 69, 56},
    {14, 17, 22, 29, 51, 87, 80, 62},
    {18, 22, 37, 56, 68, 109, 103, 77},
    {24, 35, 55, 64, 81, 104, 113, 92},
    {49, 64, 78, 87, 103, 121, 120, 101},
    {72, 92, 95, 98, 112, 100, 103, 99}};

const int16_t Qt_chrominance[8][8] = {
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
    uint8_t **R;
    uint8_t **G;
    uint8_t **B;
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
    int32_t freq;
    int16_t *HCode;
    int16_t len;
} HTable;

/* Struct to store Huffman table */
typedef struct {
    HTable *hTable;
    int32_t sym_cnt;
} HTableList;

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
    int addressSize = sizeof(int *);  // Variable's address size in this environment.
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

/// @brief Free memory allocate in `imread()'.
/// @param image The address of pointer to instance of BMPImage.
void imCleanup(BMPImage *image) {
    /* Notice that each `imread()' need a corresponding `imCleanup()'. */
    free_2D_arr((void **)image->pixel.B, image->header.biHeight);
    free_2D_arr((void **)image->pixel.G, image->header.biHeight);
    free_2D_arr((void **)image->pixel.R, image->header.biHeight);
    free(image);
}

/// @brief RGB -> YCbCr.
YCbCr *RGBToYCbCr(RGB *rgb, BMPImage *image) {
    YCbCr *ycbcr = malloc(sizeof(YCbCr));
    ycbcr->Y = (float **)alloc_2D_arr(sizeof(float), image->header.biHeight, image->header.biWidth);
    ycbcr->Cb = (float **)alloc_2D_arr(sizeof(float), image->header.biHeight, image->header.biWidth);
    ycbcr->Cr = (float **)alloc_2D_arr(sizeof(float), image->header.biHeight, image->header.biWidth);
    for (int h = 0; h < image->header.biHeight; h++) {
        for (int w = 0; w < image->header.biWidth; w++) {
            ycbcr->Y[h][w] = 0.299 * rgb->R[h][w] + 0.587 * rgb->G[h][w] + 0.114 * rgb->B[h][w];
            ycbcr->Cb[h][w] = -0.168736 * rgb->R[h][w] - 0.331264 * rgb->G[h][w] + 0.5 * rgb->B[h][w] + 128;
            ycbcr->Cr[h][w] = 0.5 * rgb->R[h][w] - 0.418688 * rgb->G[h][w] - 0.081312 * rgb->B[h][w] + 128;
        }
    }
    return ycbcr;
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
             * Following for loop calculate a 8x8 image pixel info.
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
    /* Set values in `beta' according to formula of DCT. */
    beta[0][0] = 1 / sqrt(2);
    for (int i = 1; i < row; i++) {
        beta[i][0] = 1;
    }
    return beta;
}

/// @brief f -> F.
/// @note Calculate DCT for 8x8 pixel points.
float ****DCT(float **f, float **beta, float ****basis_vector, int M, int N) {
    float ****F = (float ****)alloc_4D_arr(sizeof(float), M, N, H, W);
    /* Apply 2D-DCT 64*64 times. */
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            /* `target_8x8' is used to store a MCU slice from origin image. */
            float target_8x8[8][8];
            /* Calculate DCT of a MCU. */
            for (int u = 0; u < H; u++) {
                for (int v = 0; v < W; v++) {
                    /* Calculate DCT of one pixel. */
                    float tmp = 0;
                    for (int r = 0; r < H; r++) {
                        for (int c = 0; c < W; c++) {
                            /* Slice 8x8 block from origin image. */
                            target_8x8[r][c] = f[r + m * H][c + n * W];
                            target_8x8[r][c] -= 128;
                            tmp += target_8x8[r][c] * basis_vector[u][v][r][c];
                        }
                    }
                    tmp *= 2 / sqrt(H * W) * beta[u][0] * beta[v][0];
                    F[m][n][u][v] = tmp;
                }
            }
        }
    }
    return F;
}

/// @brief F -> qF.
/// @note Apply dot quotient.
/// @param Q Quantization table.
int16_t ****dotQuotient(float ****F, const int16_t Q[8][8], int M, int N) {
    int16_t ****qF = (int16_t ****)alloc_4D_arr(sizeof(int16_t), M, N, H, W);
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            /* Take each 8x8 and `F_q = F ./ Q'. */
            for (int u = 0; u < H; u++) {
                for (int v = 0; v < W; v++) {
                    qF[m][n][u][v] = (int16_t)round(F[m][n][u][v] / Q[u][v]);
                }
            }
        }
    }
    return qF;
}

/// @brief Find eF.
/// @note eF = F - qF * Q.
float ****findQtError(int16_t ****qF, float ****F, const int16_t Q[8][8], int M, int N) {
    float ****eF = (float ****)alloc_4D_arr(sizeof(float), M, N, H, W);
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            /* Take each 8x8 and `eF = F - qF * Q'*/
            for (int u = 0; u < H; u++) {
                for (int v = 0; v < W; v++) {
                    eF[m][n][u][v] = F[m][n][u][v] - (float)(qF[m][n][u][v] * Q[u][v]);
                }
            }
        }
    }
    return eF;
}

float **findSQNR(float ****F, float ****eF, int M, int N) {
    float **SQNR = (float **)alloc_2D_arr(sizeof(float), H, W);
    float p[H][W] = {0};
    float p0[H][W] = {0};
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            /* Take each 8x8  */
            for (int u = 0; u < H; u++) {
                for (int v = 0; v < W; v++) {
                    p[u][v] += pow(F[m][n][u][v], 2);
                    p0[u][v] += pow(eF[m][n][u][v], 2);
                }
            }
        }
    }
    for (int u = 0; u < H; u++) {
        for (int v = 0; v < W; v++) {
            p[u][v] /= (M * N);
            p0[u][v] /= (M * N);
            SQNR[u][v] = 10 * log10(p[u][v] / p0[u][v]);
        }
    }
    return SQNR;
}

/// @brief qF -> qF_zz.
/// @note For each MCU, apply zigzag.
int16_t ***zigzag(int16_t ****F_q, int M, int N) {
    int16_t ***qF_zz = (int16_t ***)alloc_3D_arr(sizeof(int16_t), M, N, H * W);
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            /* A MCU (8x8 block). */
            for (int u = 0; u < H; u++) {
                for (int v = 0; v < W; v++) {
                    qF_zz[m][n][ZZTable[u][v]] = F_q[m][n][u][v];
                }
            }
        }
    }
    return qF_zz;
}

/// @brief qF_zz -> DPCM.
/// @note `DPCM' is a 1D array.
int8_t *DPCM(int16_t ***qF_zz, int M, int N) {
    int8_t *DPCM = malloc(sizeof(int8_t) * M * N);
    for (int m = 0; m < M; m++) {
        for (int n = N - 1; n > 0; n--) {
            qF_zz[m][n][0] = qF_zz[m][n][0] - qF_zz[m][n - 1][0];
        }
    }
    for (int m = M - 1; m > 0; m--) {
        qF_zz[m][0][0] = qF_zz[m][0][0] - qF_zz[m - 1][0][0];
    }
    /* Save DC value to a 1D array. */
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            DPCM[n + m * N] = qF_zz[m][n][0];
        }
    }
    return DPCM;
}

/// @brief qF_zz -> RLE.
/// @note `RLE' is a 1D array, compute an entire MCU.
int8_t *RLE(int16_t ***qF_zz, int *len_sum, int M, int N) {
    int8_t *RLE = NULL;
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            /* Take a MCU and apply RLE. */
            int8_t tmp[128] = {0};
            int len = 0;
            int zero_cnt = 0;
            /* Start form 0 ~ 63 (ALL value). */
            for (int i = 0; i < 64; i++) {
                if (qF_zz[m][n][i] != 0) {
                    tmp[len++] = zero_cnt;
                    tmp[len++] = qF_zz[m][n][i];
                    zero_cnt = 0;
                } else {
                    zero_cnt++;
                }
            }
            tmp[len++] = 0;
            tmp[len++] = 0;
            RLE = realloc(RLE, sizeof(int8_t) * (*len_sum + len));
            for (int i = 0; i < len; i++) {
                RLE[i + *len_sum] = tmp[i];
            }
            *len_sum += len;
        }
    }
    return RLE;
}

/// @brief qF_zz -> RLEAC.
/// @note `RLEAC' is a 1D array, for only AC part of a MCU.
int8_t *RLEAC(int16_t ***qF_zz, int *len_sum, int M, int N) {
    int8_t *RLEAC = NULL;
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            /* Take a MCU and apply RLE. */
            int8_t tmp[128] = {0};
            int len = 0;
            int zero_cnt = 0;
            /* Start form 1 ~ 63 (AC value). */
            for (int i = 1; i < 64; i++) {
                if (qF_zz[m][n][i] != 0) {
                    tmp[len++] = zero_cnt;
                    tmp[len++] = qF_zz[m][n][i];
                    zero_cnt = 0;
                } else {
                    zero_cnt++;
                }
            }
            tmp[len++] = 0;
            tmp[len++] = 0;
            RLEAC = realloc(RLEAC, sizeof(int8_t) * (*len_sum + len));
            for (int i = 0; i < len; i++) {
                RLEAC[i + *len_sum] = tmp[i];
            }
            *len_sum += len;
        }
    }
    return RLEAC;
}

/// @brief Append arr2 after arr1 and assign to arr3.
int8_t *arrMerge(int8_t *arr1, int8_t *arr2, int len1, int len2) {
    int8_t *arrOut = malloc(sizeof(int8_t) * (len1 + len2));
    int index = 0;
    for (int i = 0; i < len1; i++, index++) {
        arrOut[index] = arr1[i];
    }
    for (int i = 0; i < len2; i++, index++) {
        arrOut[index] = arr2[i];
    }
    return arrOut;
}

/// @brief Traverse Huffman tree.
void HTreeTraversal(Node *root, int arr[], int top, HTableList *tList, FILE *fpOut) {
    static int cnt = 0;
    if (root->lchild) {
        arr[top] = 0;
        HTreeTraversal(root->lchild, arr, top + 1, tList, fpOut);
    }
    if (root->rchild) {
        arr[top] = 1;
        HTreeTraversal(root->rchild, arr, top + 1, tList, fpOut);
    }
    if (root->lchild == NULL && root->rchild == NULL) {
        fprintf(fpOut, "\n");
        fprintf(fpOut, "%6d:%6d | ", root->symbol, root->freq);
        tList->hTable[cnt].symbol = root->symbol;
        tList->hTable[cnt].freq = root->freq;

        /* Print the array. */
        tList->hTable[cnt].HCode = malloc(sizeof(int) * top);
        for (int i = 0; i < top; i++) {
            fprintf(fpOut, "%d", arr[i]);
            tList->hTable[cnt].HCode[i] = arr[i];
        }
        tList->hTable[cnt].len = top;

        cnt++;
        if (cnt == tList->sym_cnt)
            cnt = 0;
    }
}

/// @brief Generate Huffman dict, i.e., Huffman table.
HTableList *huffmandict(int8_t *arr, int len, const char *fn, const char *type) {
    /**
     * 1. Create Huffman tree.
     * calculate statistics of DPCM or RLE.
     * Find max-min value of DPCM or RLE.
     */
    int8_t max = INT8_MIN;
    int8_t min = INT8_MAX;
    for (int i = 0; i < len; i++) {
        if (arr[i] > max)
            max = arr[i];
        if (arr[i] < min)
            min = arr[i];
    }
    /**
     * Create Python like dict in C, to record
     * the occurance times of different symbol in DPCM or RLE.
     */
    HTableList *tList = malloc(sizeof(HTableList));
    tList->sym_cnt = 0;  // Number of symbols in huffman tree.
    Node *forest = calloc(sizeof(Node), abs(max - min) + 1);
    for (int i = 0; i < len; i++) {
        int j;
        for (j = 0; j < tList->sym_cnt; j++) {
            if (arr[i] == forest[j].symbol) {
                forest[j].freq++;
                break;
            }
        }
        if (j == tList->sym_cnt) {
            forest[tList->sym_cnt].symbol = arr[i];
            forest[tList->sym_cnt].freq++;
            tList->sym_cnt++;
        }
    }
    /* Keep track of length of forest, and point to the end of it. */
    int top = tList->sym_cnt;  // Keep track at the end of the `forest'. (like top of stack)
    // qsort(forest, top, sizeof(Node), cmp1);
    Node *rootNode;  // Root of Huffman tree.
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
    tList->hTable = malloc(sizeof(HTable) * tList->sym_cnt);
    /* Store transform pair in hTable. */
    char filename[30];
    sprintf(filename, "codebook_%s.txt", type);
    FILE *fpOut = fopen(filename, "w");
    fprintf(fpOut, "Symbol:  freq | Huffman code");
    HTreeTraversal(rootNode, arrH, depth, tList, fpOut);
    fclose(fpOut);
    return tList;
}

/// @brief According to huffman table, apply huffman encode.
uint8_t *huffmanenco(int8_t *arrIn, int len, HTableList *tList, int *h_flag) {
    uint8_t *arrOut = malloc(sizeof(uint8_t) * len * 24);
    for (int i = 0; i < len; i++) {
        for (int j = 0; j < tList->sym_cnt; j++) {
            if (arrIn[i] == tList->hTable[j].symbol) {
                for (int t = 0; t < tList->hTable[j].len; t++) {
                    arrOut[(*h_flag)++] = tList->hTable[j].HCode[t];
                }
                continue;
            }
        }
    }
    return arrOut;
}

void printRGB(const char *fn, uint8_t **arr, int dim2, int dim1) {
    FILE *fpOut = fopen(fn, "w");
    for (int i = 0; i < dim2; i++) {
        for (int j = 0; j < dim1; j++) {
            fprintf(fpOut, "%d", arr[i][j]);
            if (j != dim1 - 1) {
                fprintf(fpOut, " ");
            }
        }
        if (i != dim2 - 1) {
            fprintf(fpOut, "\n");
        }
    }
    fclose(fpOut);
}

void printQtTable(const char *fn, const int16_t Q[8][8], int dim2, int dim1) {
    FILE *fpOut = fopen(fn, "w");
    for (int i = 0; i < dim2; i++) {
        for (int j = 0; j < dim1; j++) {
            fprintf(fpOut, "%d", Q[i][j]);
            if (j != dim1 - 1)
                fprintf(fpOut, " ");
        }
        if (i != dim2 - 1)
            fprintf(fpOut, "\n");
    }
    fclose(fpOut);
}

void printRAW4D_int16(const char *fn, int16_t ****arr, int dim4, int dim3, int dim2, int dim1) {
    FILE *fpOut = fopen(fn, "wb");
    for (int i = 0; i < dim4; i++) {
        for (int j = 0; j < dim3; j++) {
            for (int k = 0; k < dim2; k++) {
                for (int l = 0; l < dim1; l++) {
                    fwrite(&arr[i][j][k][l], sizeof(int16_t), 1, fpOut);
                }
            }
        }
    }
    fclose(fpOut);
}

void printRAW4D_float(const char *fn, float ****arr, int dim4, int dim3, int dim2, int dim1) {
    FILE *fpOut = fopen(fn, "wb");
    for (int i = 0; i < dim4; i++) {
        for (int j = 0; j < dim3; j++) {
            for (int k = 0; k < dim2; k++) {
                for (int l = 0; l < dim1; l++) {
                    fwrite(&arr[i][j][k][l], sizeof(float), 1, fpOut);
                }
            }
        }
    }
    fclose(fpOut);
}

void printRAW2D_float(const char *fn, float **arr, int dim2, int dim1) {
    FILE *fpOut = fopen(fn, "wb");
    for (int i = 0; i < dim2; i++) {
        for (int j = 0; j < dim1; j++) {
            fwrite(&arr[i][j], sizeof(float), 1, fpOut);
        }
    }
    fclose(fpOut);
}

void printASCII(const char *fn, int8_t *Y, int8_t *Cb, int8_t *Cr, int M, int N) {
    FILE *fpOut = fopen(fn, "w");
    fprintf(fpOut, "H: %d W: %d\n", M * H, N * W);
    int len1 = 0, len2 = 0, len3 = 0;
    for (int m = 0; m < M; m++) {
        for (int n = 0; n < N; n++) {
            fprintf(fpOut, "(%d,%d, Y)", m, n);
            while (1) {
                fprintf(fpOut, " %d %d", Y[len1], Y[len1 + 1]);
                if (Y[len1] == 0 && Y[len1 + 1] == 0) {
                    len1 += 2;
                    break;
                }
                len1 += 2;
            }
            fprintf(fpOut, "\n");
            fprintf(fpOut, "(%d,%d, Cb)", m, n);
            while (1) {
                fprintf(fpOut, " %d %d", Cb[len2], Cb[len2 + 1]);
                if (Cb[len2] == 0 && Cb[len2 + 1] == 0) {
                    len2 += 2;
                    break;
                }
                len2 += 2;
            }
            fprintf(fpOut, "\n");
            fprintf(fpOut, "(%d,%d, Cr)", m, n);
            while (1) {
                fprintf(fpOut, " %d %d", Cr[len3], Cr[len3 + 1]);
                if (Cr[len3] == 0 && Cr[len3 + 1] == 0) {
                    len3 += 2;
                    break;
                }
                len3 += 2;
            }
            if (m != M - 1 || n != N - 1) {
                fprintf(fpOut, "\n");
            }
        }
    }
    fclose(fpOut);
}

void printRLEBinary(const char *fn, int8_t *Y, int8_t *Cb, int8_t *Cr, int32_t len_Y, int32_t len_Cb, int32_t len_Cr, int32_t imgH, int32_t imgW) {
    FILE *fpOut = fopen(fn, "wb");
    /**
     * Self Define Header:
     * imgH   4bytes
     * imgW   4bytes
     * len_Y  4bytes
     * len_Cb 4bytes
     * len_Cr 4bytes
     */
    fwrite(&imgH, sizeof(int32_t), 1, fpOut);
    fwrite(&imgW, sizeof(int32_t), 1, fpOut);
    fwrite(&len_Y, sizeof(int32_t), 1, fpOut);
    fwrite(&len_Cb, sizeof(int32_t), 1, fpOut);
    fwrite(&len_Cr, sizeof(int32_t), 1, fpOut);

    for (int i = 0; i < len_Y; i++) {
        fwrite(&Y[i], sizeof(int8_t), 1, fpOut);
    }
    for (int i = 0; i < len_Cb; i++) {
        fwrite(&Cb[i], sizeof(int8_t), 1, fpOut);
    }
    for (int i = 0; i < len_Cr; i++) {
        fwrite(&Cr[i], sizeof(int8_t), 1, fpOut);
    }

    fclose(fpOut);
}

void printASCII1D(FILE *fp, uint8_t *arr, int len) {
    fprintf(fp, "\n");
    for (int i = 0; i < len; i++) {
        fprintf(fp, "%d", arr[i]);
        if (i != len - 1)
            fprintf(fp, " ");
    }
}

void prinfHCodeHeader(FILE *fpOut, int imgH, int imgW, int Hlen_DC_Y, int Hlen_DC_Cb, int Hlen_DC_Cr, int Hlen_AC_Y, int Hlen_AC_Cb, int Hlen_AC_Cr, int lenDC, int lenAC_Y, int lenAC_Cb, int lenAC_Cr) {
    /**
     * Self Define Header:
     * NAME:             SIZE: 56 bytes in total
     * imgH            | 4bytes
     * imgW            | 4bytes
     * DC_Y            | 4bytes
     * DC_Y  DecodeLen | 4bytes
     * DC_Cb           | 4bytes
     * DC_Cb DecodeLen | 4bytes
     * DC_Cr           | 4bytes
     * DC_Cr DecodeLen | 4bytes
     * AC_Y            | 4bytes
     * AC_Y  DecodeLen | 4bytes
     * AC_Cb           | 4bytes
     * AC_Cb DecodeLen | 4bytes
     * AC_Cr           | 4bytes
     * AC_Cr DecodeLen | 4bytes
     */
    fwrite(&imgH, sizeof(int32_t), 1, fpOut);
    fwrite(&imgW, sizeof(int32_t), 1, fpOut);
    fwrite(&Hlen_DC_Y, sizeof(int32_t), 1, fpOut);
    fwrite(&lenDC, sizeof(int32_t), 1, fpOut);
    fwrite(&Hlen_DC_Cb, sizeof(int32_t), 1, fpOut);
    fwrite(&lenDC, sizeof(int32_t), 1, fpOut);
    fwrite(&Hlen_DC_Cr, sizeof(int32_t), 1, fpOut);
    fwrite(&lenDC, sizeof(int32_t), 1, fpOut);
    fwrite(&Hlen_AC_Y, sizeof(int32_t), 1, fpOut);
    fwrite(&lenAC_Y, sizeof(int32_t), 1, fpOut);
    fwrite(&Hlen_AC_Cb, sizeof(int32_t), 1, fpOut);
    fwrite(&lenAC_Cb, sizeof(int32_t), 1, fpOut);
    fwrite(&Hlen_AC_Cr, sizeof(int32_t), 1, fpOut);
    fwrite(&lenAC_Cr, sizeof(int32_t), 1, fpOut);
}

void printHCodeBinary(FILE *fpOut, int8_t *arr, int inLen) {
    int compressLen = inLen / 8;
    int extra = inLen % 8;
    uint8_t *compress = calloc(sizeof(uint8_t), compressLen + 1);
    int outLen;
    for (outLen = 0; outLen < compressLen; outLen++) {
        for (int i = 0; i < 8; i++) {
            compress[outLen] += arr[i + outLen * 8];
            if (i != 7)
                compress[outLen] <<= 1;
        }
    }

    if (extra != 0) {
        for (int i = 0; i < extra; i++) {
            compress[outLen] += arr[i + outLen * 8];
            if (i != extra - 1)
                compress[outLen] <<= 1;
        }
        outLen++;
    }
    fwrite(compress, sizeof(uint8_t), outLen, fpOut);
    free(compress);
}

void showSQNR(float **SQNR) {
    static int cnt = 0;
    char type[3][5] = {"Y", "Cb", "Cr"};
    printf("%s:\n", type[cnt++]);
    for (int i = 0; i < H; i++) {
        for (int j = 0; j < W; j++) {
            printf("%7.3f", SQNR[i][j]);
            if (j != W - 1)
                printf(" ");
        }
        printf("\n");
    }
    printf("\n");
}

void findCmpRatioRLE(int len_Y, int len_Cb, int len_Cr, int M, int N) {
    float Y, Cb, Cr, total;
    Y = (float)len_Y / (M * N * H * W);
    Cb = (float)len_Cb / (M * N * H * W);
    Cr = (float)len_Cr / (M * N * H * W);
    total = (float)(len_Y + len_Cb + len_Cr) / (3 * M * N * H * W);
    printf("Compression Ratio:\n");
    printf("Y : %f\nCb: %f\nCr: %f\nTotal: %f\n", Y, Cb, Cr, total);
}

float findSegAvgCodeLen(HTableList *tList, int total_num) {
    float avg_bits = 0;
    for (int i = 0; i < tList->sym_cnt; i++) {
        avg_bits += (float)tList->hTable[i].freq / total_num * tList->hTable[i].len;
    }
    return avg_bits;
}

void printAvgCodeLen(float avg1, float avg2, float avg3, float avg4, float p1, float p2, float p3, float p4) {
    printf("Average bits of huffman code: %f\n", p1 * avg1 + p2 * avg2 + p3 * avg3 + p4 * avg4);
}

void findCmpRatioHuffman(int Hlen_DC_Y, int Hlen_DC_Cb, int Hlen_DC_Cr, int Hlen_AC_Y, int Hlen_AC_Cb, int Hlen_AC_Cr, int M, int N) {
    int hLenTotal = Hlen_DC_Y / 8 + Hlen_DC_Y % 8 + Hlen_DC_Cb / 8 + Hlen_DC_Cb % 8 + Hlen_DC_Cr / 8 + Hlen_DC_Cr % 8 + Hlen_AC_Y / 8 + Hlen_AC_Y % 8 + Hlen_AC_Cb / 8 + Hlen_AC_Cb % 8 + Hlen_AC_Cr / 8 + Hlen_AC_Cr % 8;
    printf("Compression Ratio: %f\n", (float)hLenTotal / (3 * M * N * H * W));
}

void function0(const char *fn, const char *argv3, const char *argv4, const char *argv5, const char *argv6) {
    /* Read the input BMP */
    BMPImage *image = imread(fn);
    /* Declaration of required variables */
    const int M = image->header.biHeight / H;  // 504 in this case.
    const int N = image->header.biWidth / W;   // 378 in this case.

    /* Output `RGB.txt'. */
    printRGB(argv3, image->pixel.R, image->header.biHeight, image->header.biWidth);
    printRGB(argv4, image->pixel.G, image->header.biHeight, image->header.biWidth);
    printRGB(argv5, image->pixel.B, image->header.biHeight, image->header.biWidth);

    /* Output dim.txt */
    FILE *fpOut = fopen(argv6, "w");
    fprintf(fpOut, "H: %d\nW: %d\n", image->header.biHeight, image->header.biWidth);
    fclose(fpOut);

    /* free memory allocation */
    imCleanup(image);
}

void function1(const char *fn, const char *argv3, const char *argv4, const char *argv5, const char *argv6, const char *argv7, const char *argv8, const char *argv9, const char *argv10, const char *argv11, const char *argv12) {
    /* Read the input BMP */
    BMPImage *image = imread(fn);
    /* Declaration of required variables. */
    const int M = image->header.biHeight / H;  // 504 in this case.
    const int N = image->header.biWidth / W;   // 378 in this case.

    /* RGB -> YCbCr */
    YCbCr *ycbcr = RGBToYCbCr(&image->pixel, image);

    /* 2D-DCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* f -> F */
    float ****F_Y = DCT(ycbcr->Y, beta, basis_vector, M, N);
    float ****F_Cb = DCT(ycbcr->Cb, beta, basis_vector, M, N);
    float ****F_Cr = DCT(ycbcr->Cr, beta, basis_vector, M, N);

    /* Quantization */
    /* F -> qF */
    int16_t ****qF_Y = dotQuotient(F_Y, Qt_luminance, M, N);
    int16_t ****qF_Cb = dotQuotient(F_Cb, Qt_chrominance, M, N);
    int16_t ****qF_Cr = dotQuotient(F_Cr, Qt_chrominance, M, N);

    /* Find quantization error */
    /* qF, F -> eF */
    float ****eF_Y = findQtError(qF_Y, F_Y, Qt_luminance, M, N);
    float ****eF_Cb = findQtError(qF_Cb, F_Cb, Qt_chrominance, M, N);
    float ****eF_Cr = findQtError(qF_Cr, F_Cr, Qt_chrominance, M, N);

    /* Find SQNR */
    /* F, eF -> SQNR */
    float **SQNR_Y = findSQNR(F_Y, eF_Y, M, N);
    float **SQNR_Cb = findSQNR(F_Cb, eF_Cb, M, N);
    float **SQNR_Cr = findSQNR(F_Cr, eF_Cr, M, N);

    /* Output `Qt.txt' (Quantization table) */
    printQtTable(argv3, Qt_luminance, H, W);
    printQtTable(argv4, Qt_chrominance, H, W);
    printQtTable(argv5, Qt_chrominance, H, W);

    /* Output `dim.txt' */
    FILE *fpOut = fopen(argv6, "w");
    fprintf(fpOut, "H: %d\nW: %d\n", image->header.biHeight, image->header.biWidth);
    fclose(fpOut);

    /* Output `qF.raw' */
    printRAW4D_int16(argv7, qF_Y, M, N, H, W);
    printRAW4D_int16(argv8, qF_Cb, M, N, H, W);
    printRAW4D_int16(argv9, qF_Cr, M, N, H, W);

    /* Output `eF.raw' */
    printRAW4D_float(argv10, eF_Y, M, N, H, W);
    printRAW4D_float(argv11, eF_Cb, M, N, H, W);
    printRAW4D_float(argv12, eF_Cr, M, N, H, W);

    /* Display SQNR of Y/Cb/Cr on screen. */
    showSQNR(SQNR_Y);
    showSQNR(SQNR_Cb);
    showSQNR(SQNR_Cr);

    /* free memory allocation */
    free_2D_arr((void **)SQNR_Y, H);
    free_2D_arr((void **)SQNR_Cb, H);
    free_2D_arr((void **)SQNR_Cr, H);
    free_4D_arr((void ****)eF_Y, M, N, H);
    free_4D_arr((void ****)eF_Cb, M, N, H);
    free_4D_arr((void ****)eF_Cr, M, N, H);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_2D_arr((void **)ycbcr->Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr->Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr->Cr, image->header.biHeight);
    free(ycbcr);
    imCleanup(image);
}

void function2a(const char *fn, const char *argv4) {
    /* Read the input BMP */
    BMPImage *image = imread(fn);
    /* Declaration of required variables */
    const int M = image->header.biHeight / H;  // 504 in this case.
    const int N = image->header.biWidth / W;   // 378 in this case.

    /* RGB -> YCbCr */
    YCbCr *ycbcr = RGBToYCbCr(&image->pixel, image);

    /* 2D-DCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* f -> F */
    float ****F_Y = DCT(ycbcr->Y, beta, basis_vector, M, N);
    float ****F_Cb = DCT(ycbcr->Cb, beta, basis_vector, M, N);
    float ****F_Cr = DCT(ycbcr->Cr, beta, basis_vector, M, N);

    /* Quantization */
    /* F -> qF */
    int16_t ****qF_Y = dotQuotient(F_Y, Qt_luminance, M, N);
    int16_t ****qF_Cb = dotQuotient(F_Cb, Qt_chrominance, M, N);
    int16_t ****qF_Cr = dotQuotient(F_Cr, Qt_chrominance, M, N);

    /* Zig-zag */
    /* qF -> qF_zz */
    int16_t ***qF_zz_Y = zigzag(qF_Y, M, N);
    int16_t ***qF_zz_Cb = zigzag(qF_Cb, M, N);
    int16_t ***qF_zz_Cr = zigzag(qF_Cr, M, N);

    /* DPCM (For DC values, 0) */
    /* qF_zz -> DPCM. (Also modify qF_zz) */
    int32_t lenDC = M * N;  // Record length of DPCM
    int8_t *DPCM_DC_Y = DPCM(qF_zz_Y, M, N);
    int8_t *DPCM_DC_Cb = DPCM(qF_zz_Cb, M, N);
    int8_t *DPCM_DC_Cr = DPCM(qF_zz_Cr, M, N);

    /* RLE (For ALL values, 0 ~ 63) */
    /* F_q_zz -> RLE */
    int32_t len_Y = 0, len_Cb = 0, len_Cr = 0;  // Record length of RLE
    int8_t *RLE_Y = RLE(qF_zz_Y, &len_Y, M, N);
    int8_t *RLE_Cb = RLE(qF_zz_Cb, &len_Cb, M, N);
    int8_t *RLE_Cr = RLE(qF_zz_Cr, &len_Cr, M, N);

    /* Output `rle_code.txt' */
    printASCII(argv4, RLE_Y, RLE_Cb, RLE_Cr, M, N);

    /* free memory allocation */
    free(RLE_Y), free(RLE_Cb), free(RLE_Cr);
    free(DPCM_DC_Y), free(DPCM_DC_Cb), free(DPCM_DC_Cr);
    free_3D_arr((void ***)qF_zz_Y, M, N);
    free_3D_arr((void ***)qF_zz_Cb, M, N);
    free_3D_arr((void ***)qF_zz_Cr, M, N);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_2D_arr((void **)ycbcr->Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr->Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr->Cr, image->header.biHeight);
    free(ycbcr);
    imCleanup(image);
}

void function2b(const char *fn, const char *argv4) {
    /* Read the input BMP */
    BMPImage *image = imread(fn);
    /* Declaration of required variables */
    const int M = image->header.biHeight / H;  // 504 in this case.
    const int N = image->header.biWidth / W;   // 378 in this case.

    /* RGB -> YCbCr */
    YCbCr *ycbcr = RGBToYCbCr(&image->pixel, image);

    /* 2D-DCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* f -> F */
    float ****F_Y = DCT(ycbcr->Y, beta, basis_vector, M, N);
    float ****F_Cb = DCT(ycbcr->Cb, beta, basis_vector, M, N);
    float ****F_Cr = DCT(ycbcr->Cr, beta, basis_vector, M, N);

    /* Quantization */
    /* F -> qF */
    int16_t ****qF_Y = dotQuotient(F_Y, Qt_luminance, M, N);
    int16_t ****qF_Cb = dotQuotient(F_Cb, Qt_chrominance, M, N);
    int16_t ****qF_Cr = dotQuotient(F_Cr, Qt_chrominance, M, N);

    /* Zig-zag */
    /* qF -> qF_zz */
    int16_t ***qF_zz_Y = zigzag(qF_Y, M, N);
    int16_t ***qF_zz_Cb = zigzag(qF_Cb, M, N);
    int16_t ***qF_zz_Cr = zigzag(qF_Cr, M, N);

    /* DPCM (For DC values, 0) */
    /* qF_zz -> DPCM. (Also modify qF_zz) */
    int32_t lenDC = M * N;  // Record length of DPCM
    int8_t *DPCM_DC_Y = DPCM(qF_zz_Y, M, N);
    int8_t *DPCM_DC_Cb = DPCM(qF_zz_Cb, M, N);
    int8_t *DPCM_DC_Cr = DPCM(qF_zz_Cr, M, N);

    /* RLE (For ALL values, 0 ~ 63) */
    /* F_q_zz -> RLE */
    int32_t len_Y = 0, len_Cb = 0, len_Cr = 0;  // Record length of RLE
    int8_t *RLE_Y = RLE(qF_zz_Y, &len_Y, M, N);
    int8_t *RLE_Cb = RLE(qF_zz_Cb, &len_Cb, M, N);
    int8_t *RLE_Cr = RLE(qF_zz_Cr, &len_Cr, M, N);

    /* Output `rle_code.bin' */
    printRLEBinary(argv4, RLE_Y, RLE_Cb, RLE_Cr, len_Y, len_Cb, len_Cr, image->header.biHeight, image->header.biWidth);

    /* Show compression ratio of RLE encode. */
    findCmpRatioRLE(len_Y, len_Cb, len_Cr, M, N);

    /* free memory allocation */
    free(RLE_Y), free(RLE_Cb), free(RLE_Cr);
    free(DPCM_DC_Y), free(DPCM_DC_Cb), free(DPCM_DC_Cr);
    free_3D_arr((void ***)qF_zz_Y, M, N);
    free_3D_arr((void ***)qF_zz_Cb, M, N);
    free_3D_arr((void ***)qF_zz_Cr, M, N);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_2D_arr((void **)ycbcr->Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr->Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr->Cr, image->header.biHeight);
    free(ycbcr);
    imCleanup(image);
}

void function3a(const char *fn, const char *argv4, const char *argv5) {
    /* Read the input BMP */
    BMPImage *image = imread(fn);
    /* Declaration of required variables */
    const int M = image->header.biHeight / H;  // 504 in this case.
    const int N = image->header.biWidth / W;   // 378 in this case.

    /* RGB -> YCbCr */
    YCbCr *ycbcr = RGBToYCbCr(&image->pixel, image);

    /* 2D-DCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* f -> F */
    float ****F_Y = DCT(ycbcr->Y, beta, basis_vector, M, N);
    float ****F_Cb = DCT(ycbcr->Cb, beta, basis_vector, M, N);
    float ****F_Cr = DCT(ycbcr->Cr, beta, basis_vector, M, N);

    /* Quantization */
    /* F -> qF */
    int16_t ****qF_Y = dotQuotient(F_Y, Qt_luminance, M, N);
    int16_t ****qF_Cb = dotQuotient(F_Cb, Qt_chrominance, M, N);
    int16_t ****qF_Cr = dotQuotient(F_Cr, Qt_chrominance, M, N);

    /* Zig-zag */
    /* qF -> qF_zz */
    int16_t ***qF_zz_Y = zigzag(qF_Y, M, N);
    int16_t ***qF_zz_Cb = zigzag(qF_Cb, M, N);
    int16_t ***qF_zz_Cr = zigzag(qF_Cr, M, N);

    /* DPCM (For DC values, 0) */
    /* qF_zz -> DPCM. (Also modify qF_zz) */
    int32_t lenDC = M * N;  // Record length of DPCM
    int8_t *DPCM_DC_Y = DPCM(qF_zz_Y, M, N);
    int8_t *DPCM_DC_Cb = DPCM(qF_zz_Cb, M, N);
    int8_t *DPCM_DC_Cr = DPCM(qF_zz_Cr, M, N);

    /* RLEAC (For AC values, 1 ~ 63) */
    /* F_q_zz -> RLEAC */
    int32_t lenAC_Y = 0, lenAC_Cb = 0, lenAC_Cr = 0;  // Record length of RLE
    int8_t *RLE_AC_Y = RLEAC(qF_zz_Y, &lenAC_Y, M, N);
    int8_t *RLE_AC_Cb = RLEAC(qF_zz_Cb, &lenAC_Cb, M, N);
    int8_t *RLE_AC_Cr = RLEAC(qF_zz_Cr, &lenAC_Cr, M, N);

    /* Huffman code */
    /**
     * Special process -> merge Cb and Cr.
     * So we can find the statistics of Cb + Cr;
     */
    int8_t *DPCM_DC_CbCr = arrMerge(DPCM_DC_Cb, DPCM_DC_Cr, lenDC, lenDC);
    int8_t *RLE_AC_CbCr = arrMerge(RLE_AC_Cb, RLE_AC_Cr, lenAC_Cb, lenAC_Cr);

    /* 1. Create Huffman tree. */
    /**
     * Output `codebook.txt' at the same time.
     * Also, `huffmandict' will return a list, where each element
     * contains the symbol and the correspond huffman code.
     */
    HTableList *HT_DC_Y = huffmandict(DPCM_DC_Y, lenDC, argv4, "DC_Y");
    HTableList *HT_DC_CbCr = huffmandict(DPCM_DC_CbCr, lenDC * 2, argv4, "DC_CbCr");
    HTableList *HT_AC_Y = huffmandict(RLE_AC_Y, lenAC_Y, argv4, "AC_Y");
    HTableList *HT_AC_CbCr = huffmandict(RLE_AC_CbCr, lenAC_Cb + lenAC_Cr, argv4, "AC_CbCr");

    /* 2. Huffman encode. */
    /**
     * Apply huffman encode.
     * Here we use four codebooks when doing huffman encode.
     */
    /* Record the array length after huffman encode. */
    int32_t Hlen_DC_Y = 0, Hlen_DC_Cb = 0, Hlen_DC_Cr = 0, Hlen_AC_Y = 0, Hlen_AC_Cb = 0, Hlen_AC_Cr = 0;
    /* `H_xx_x' stores the result of huffman encode. */
    uint8_t *H_DC_Y = huffmanenco(DPCM_DC_Y, lenDC, HT_DC_Y, &Hlen_DC_Y);
    uint8_t *H_DC_Cb = huffmanenco(DPCM_DC_Cb, lenDC, HT_DC_CbCr, &Hlen_DC_Cb);
    uint8_t *H_DC_Cr = huffmanenco(DPCM_DC_Cr, lenDC, HT_DC_CbCr, &Hlen_DC_Cr);
    uint8_t *H_AC_Y = huffmanenco(RLE_AC_Y, lenAC_Y, HT_AC_Y, &Hlen_AC_Y);
    uint8_t *H_AC_Cb = huffmanenco(RLE_AC_Cb, lenAC_Cb, HT_AC_CbCr, &Hlen_AC_Cb);
    uint8_t *H_AC_Cr = huffmanenco(RLE_AC_Cr, lenAC_Cr, HT_AC_CbCr, &Hlen_AC_Cr);

    /* Output `huffman_code.txt' */
    FILE *fpOut = fopen(argv5, "w");
    fprintf(fpOut, "H: %d W: %d\n", image->header.biHeight, image->header.biWidth);
    fprintf(fpOut, "DC_Y:%d DecodeLen:%d\nDC_Cb:%d DecodeLen:%d\nDC_Cr:%d DecodeLen:%d\n", Hlen_DC_Y, lenDC, Hlen_DC_Cb, lenDC, Hlen_DC_Cr, lenDC);
    fprintf(fpOut, "AC_Y:%d DecodeLen:%d\nAC_Cb:%d DecodeLen:%d\nAC_Cr:%d DecodeLen:%d\n", Hlen_AC_Y, lenAC_Y, Hlen_AC_Cb, lenAC_Cb, Hlen_AC_Cr, lenAC_Cr);
    printASCII1D(fpOut, H_DC_Y, Hlen_DC_Y);
    printASCII1D(fpOut, H_DC_Cb, Hlen_DC_Cb);
    printASCII1D(fpOut, H_DC_Cr, Hlen_DC_Cr);
    printASCII1D(fpOut, H_AC_Y, Hlen_AC_Y);
    printASCII1D(fpOut, H_AC_Cb, Hlen_AC_Cb);
    printASCII1D(fpOut, H_AC_Cr, Hlen_AC_Cr);

    /* free memory allocation */
    free(H_DC_Y), free(H_DC_Cb), free(H_DC_Cr), free(H_AC_Y), free(H_AC_Cb), free(H_AC_Cr);
    free(DPCM_DC_CbCr), free(RLE_AC_CbCr);
    free(RLE_AC_Y), free(RLE_AC_Cb), free(RLE_AC_Cr);
    free(DPCM_DC_Y), free(DPCM_DC_Cb), free(DPCM_DC_Cr);
    free_3D_arr((void ***)qF_zz_Y, M, N);
    free_3D_arr((void ***)qF_zz_Cb, M, N);
    free_3D_arr((void ***)qF_zz_Cr, M, N);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_2D_arr((void **)ycbcr->Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr->Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr->Cr, image->header.biHeight);
    free(ycbcr);
    imCleanup(image);
}

void function3b(const char *fn, const char *argv4, const char *argv5) {
    /* Read the input BMP */
    BMPImage *image = imread(fn);
    /* Declaration of required variables */
    const int M = image->header.biHeight / H;  // 504 in this case.
    const int N = image->header.biWidth / W;   // 378 in this case.

    /* RGB -> YCbCr */
    YCbCr *ycbcr = RGBToYCbCr(&image->pixel, image);

    /* 2D-DCT */
    /* Set value in `beta[][]' for DCT formula. */
    float **beta = setBeta(H, 1);
    /* Generate basis vector for 2D-DCT, store result at `basis_vector'. */
    float ****basis_vector = basisGenerator();
    /* f -> F */
    float ****F_Y = DCT(ycbcr->Y, beta, basis_vector, M, N);
    float ****F_Cb = DCT(ycbcr->Cb, beta, basis_vector, M, N);
    float ****F_Cr = DCT(ycbcr->Cr, beta, basis_vector, M, N);

    /* Quantization */
    /* F -> qF */
    int16_t ****qF_Y = dotQuotient(F_Y, Qt_luminance, M, N);
    int16_t ****qF_Cb = dotQuotient(F_Cb, Qt_chrominance, M, N);
    int16_t ****qF_Cr = dotQuotient(F_Cr, Qt_chrominance, M, N);

    /* Zig-zag */
    /* qF -> qF_zz */
    int16_t ***qF_zz_Y = zigzag(qF_Y, M, N);
    int16_t ***qF_zz_Cb = zigzag(qF_Cb, M, N);
    int16_t ***qF_zz_Cr = zigzag(qF_Cr, M, N);

    /* DPCM (For DC values, 0) */
    /* qF_zz -> DPCM. (Also modify qF_zz) */
    int32_t lenDC = M * N;  // Record length of DPCM
    int8_t *DPCM_DC_Y = DPCM(qF_zz_Y, M, N);
    int8_t *DPCM_DC_Cb = DPCM(qF_zz_Cb, M, N);
    int8_t *DPCM_DC_Cr = DPCM(qF_zz_Cr, M, N);

    /* RLEAC (For AC values, 1 ~ 63) */
    /* F_q_zz -> RLEAC */
    int32_t lenAC_Y = 0, lenAC_Cb = 0, lenAC_Cr = 0;  // Record length of RLE
    int8_t *RLE_AC_Y = RLEAC(qF_zz_Y, &lenAC_Y, M, N);
    int8_t *RLE_AC_Cb = RLEAC(qF_zz_Cb, &lenAC_Cb, M, N);
    int8_t *RLE_AC_Cr = RLEAC(qF_zz_Cr, &lenAC_Cr, M, N);

    /* Huffman code */
    /**
     * Special process -> merge Cb and Cr.
     * So we can find the statistics of Cb + Cr;
     */
    int8_t *DPCM_DC_CbCr = arrMerge(DPCM_DC_Cb, DPCM_DC_Cr, lenDC, lenDC);
    int8_t *RLE_AC_CbCr = arrMerge(RLE_AC_Cb, RLE_AC_Cr, lenAC_Cb, lenAC_Cr);

    /* 1. Create Huffman tree. */
    /**
     * Output `codebook.txt' at the same time.
     * Also, `huffmandict' will return a list, where each element
     * contains the symbol and the correspond huffman code.
     */
    HTableList *HT_DC_Y = huffmandict(DPCM_DC_Y, lenDC, argv4, "DC_Y");
    HTableList *HT_DC_CbCr = huffmandict(DPCM_DC_CbCr, lenDC * 2, argv4, "DC_CbCr");
    HTableList *HT_AC_Y = huffmandict(RLE_AC_Y, lenAC_Y, argv4, "AC_Y");
    HTableList *HT_AC_CbCr = huffmandict(RLE_AC_CbCr, lenAC_Cb + lenAC_Cr, argv4, "AC_CbCr");

    /* Average Huffman code length (bits/symbol) */
    float YCbCr_len = lenDC * 3 + lenAC_Y + lenAC_Cb + lenAC_Cr;
    float avglen_DC_Y = findSegAvgCodeLen(HT_DC_Y, lenDC);
    float avglen_DC_CbCr = findSegAvgCodeLen(HT_DC_CbCr, lenDC * 2);
    float avglen_AC_Y = findSegAvgCodeLen(HT_AC_Y, lenAC_Y);
    float avglen_AC_CbCr = findSegAvgCodeLen(HT_AC_CbCr, lenAC_Cb + lenAC_Cr);
    printAvgCodeLen(avglen_DC_Y, avglen_DC_CbCr, avglen_AC_Y, avglen_AC_CbCr, lenDC / YCbCr_len, (lenDC * 2) / YCbCr_len, lenAC_Y / YCbCr_len, (lenAC_Cb + lenAC_Cr) / YCbCr_len);

    /* 2. Huffman encode. */
    /**
     * Apply huffman encode.
     * Here we use four codebooks when doing huffman encode.
     */
    /* Record the array length after huffman encode. */
    int32_t Hlen_DC_Y = 0, Hlen_DC_Cb = 0, Hlen_DC_Cr = 0, Hlen_AC_Y = 0, Hlen_AC_Cb = 0, Hlen_AC_Cr = 0;
    /* `H_xx_x' stores the result of huffman encode. */
    uint8_t *H_DC_Y = huffmanenco(DPCM_DC_Y, lenDC, HT_DC_Y, &Hlen_DC_Y);
    uint8_t *H_DC_Cb = huffmanenco(DPCM_DC_Cb, lenDC, HT_DC_CbCr, &Hlen_DC_Cb);
    uint8_t *H_DC_Cr = huffmanenco(DPCM_DC_Cr, lenDC, HT_DC_CbCr, &Hlen_DC_Cr);
    uint8_t *H_AC_Y = huffmanenco(RLE_AC_Y, lenAC_Y, HT_AC_Y, &Hlen_AC_Y);
    uint8_t *H_AC_Cb = huffmanenco(RLE_AC_Cb, lenAC_Cb, HT_AC_CbCr, &Hlen_AC_Cb);
    uint8_t *H_AC_Cr = huffmanenco(RLE_AC_Cr, lenAC_Cr, HT_AC_CbCr, &Hlen_AC_Cr);

    /* Output `huffman_code.bin' */
    FILE *fpOut = fopen(argv5, "wb");
    prinfHCodeHeader(fpOut, image->header.biHeight, image->header.biWidth, Hlen_DC_Y, Hlen_DC_Cb, Hlen_DC_Cr, Hlen_AC_Y, Hlen_AC_Cb, Hlen_AC_Cr, lenDC, lenAC_Y, lenAC_Cb, lenAC_Cr);
    printHCodeBinary(fpOut, H_DC_Y, Hlen_DC_Y);
    printHCodeBinary(fpOut, H_DC_Cb, Hlen_DC_Cb);
    printHCodeBinary(fpOut, H_DC_Cr, Hlen_DC_Cr);
    printHCodeBinary(fpOut, H_AC_Y, Hlen_AC_Y);
    printHCodeBinary(fpOut, H_AC_Cb, Hlen_AC_Cb);
    printHCodeBinary(fpOut, H_AC_Cr, Hlen_AC_Cr);
    fclose(fpOut);

    /* Show compression ratio of huffman encode. */
    findCmpRatioHuffman(Hlen_DC_Y, Hlen_DC_Cb, Hlen_DC_Cr, Hlen_AC_Y, Hlen_AC_Cb, Hlen_AC_Cr, M, N);

    /* free memory allocation */
    free(H_DC_Y), free(H_DC_Cb), free(H_DC_Cr), free(H_AC_Y), free(H_AC_Cb), free(H_AC_Cr);
    free(DPCM_DC_CbCr), free(RLE_AC_CbCr);
    free(RLE_AC_Y), free(RLE_AC_Cb), free(RLE_AC_Cr);
    free(DPCM_DC_Y), free(DPCM_DC_Cb), free(DPCM_DC_Cr);
    free_3D_arr((void ***)qF_zz_Y, M, N);
    free_3D_arr((void ***)qF_zz_Cb, M, N);
    free_3D_arr((void ***)qF_zz_Cr, M, N);
    free_4D_arr((void ****)qF_Y, M, N, H);
    free_4D_arr((void ****)qF_Cb, M, N, H);
    free_4D_arr((void ****)qF_Cr, M, N, H);
    free_4D_arr((void ****)F_Y, M, N, H);
    free_4D_arr((void ****)F_Cb, M, N, H);
    free_4D_arr((void ****)F_Cr, M, N, H);
    free_4D_arr((void ****)basis_vector, H, W, H);
    free_2D_arr((void **)beta, H);
    free_2D_arr((void **)ycbcr->Y, image->header.biHeight);
    free_2D_arr((void **)ycbcr->Cb, image->header.biHeight);
    free_2D_arr((void **)ycbcr->Cr, image->header.biHeight);
    free(ycbcr);
    imCleanup(image);
}

/* FSM state definition */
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
                        if (argc == 13)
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
                        function1(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10], argv[11], argv[12]);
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