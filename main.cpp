/*
 * =========================================================================
 *  CAMPUS 3D SCENE + LOBBY INTERIOR - Gabungan
 * =========================================================================
 *  Gabungan dari 2 scene:
 *    1) Lahan kampus (tanah, jalan, pohon, rumput) + gedung Fakultas
 *       Teknologi Informasi (badan gedung, rotunda kubah, kanopi, dsb).
 *    2) Interior lobby (lantai, resepsionis, pilar, tangga spiral,
 *       plafon, signage "FTI UKSW") yang sekarang ditempatkan PERSIS
 *       DI BALIK lubang pintu masuk pada fasad depan blok utama gedung,
 *       sehingga pemain bisa berjalan MASUK ke dalam lobby lewat pintu
 *       depan tersebut (bukan lagi scene terpisah).
 *
 *  Kompilasi (Linux):
 *      g++ main.cpp -o campus3d -lGL -lGLU -lglut
 *  Kompilasi (Windows - MinGW, perlu freeglut):
 *      g++ main.cpp -o campus3d.exe -lfreeglut -lopengl32 -lglu32
 *
 *  Kontrol:
 *      Tombol 1           : mode kamera JAUH (orbit - lihat dari atas/sekeliling)
 *      Tombol 2           : mode kamera DEKAT (jalan kaki - bisa masuk gedung)
 *
 *      -- Mode JAUH (orbit) --
 *      Panah Atas/Bawah   : maju / mundur kamera (zoom)
 *      Panah Kiri/Kanan   : putar kamera mengelilingi lahan (yaw)
 *      W / S              : naik / turun kamera
 *      Mouse drag (klik kiri) : putar sudut pandang orbit
 *
 *      -- Mode DEKAT (jalan kaki / first-person) --
 *      W / S              : jalan maju / mundur
 *      A / D              : geser kiri / kanan (strafe)
 *      Panah Kiri/Kanan   : menoleh kiri / kanan
 *      Panah Atas/Bawah   : menunduk / mendongak
 *      Mouse drag (klik kiri) : menoleh bebas (look around)
 *      Mulai di plaza depan gedung, jalan lurus (W) untuk masuk lewat
 *      pintu lobi ke dalam Gedung 1 (blok utama). Dinding fasad depan
 *      sekarang punya KOLISI: hanya bisa ditembus lewat celah pintu di
 *      tengah; begitu masuk, gerakan dibatasi oleh dinding lobby
 *      (kiri/kanan/belakang) seperti ruangan sungguhan.
 *
 *      R                  : reset kamera (sesuai mode aktif)
 *      ESC                : keluar
 * =========================================================================
 */

#include <GL/glut.h>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <vector>

// -------------------------------------------------------------------------
// Konstanta ukuran lahan
// -------------------------------------------------------------------------
const float GROUND_SIZE = 200.0f; // setengah lebar tanah (total 400x400)
const float ROAD_WIDTH = 7.0f;
const float PARKING_W = 30.0f;
const float PARKING_D = 45.0f;

// -------------------------------------------------------------------------
// Kamera: 2 mode - JAUH (orbit, lihat dari atas/sekeliling) dan
// DEKAT (jalan kaki/first-person, bisa masuk ke dalam gedung).
// -------------------------------------------------------------------------
enum CameraMode
{
    CAM_FAR = 0, // penglihatan jauh: orbit mengelilingi/di atas lahan
    CAM_NEAR = 1 // penglihatan dekat: jalan kaki, bisa masuk ke gedung
};
CameraMode camMode = CAM_FAR;

// -- Mode JAUH (orbit sederhana + free-fly, seperti sebelumnya) --
float camDist = 140.0f;
float camYaw = 35.0f;   // derajat
float camPitch = 25.0f; // derajat
float camPosX = 0.0f;
float camPosZ = 60.0f;
float camHeight = 55.0f;

// -- Mode DEKAT (jalan kaki / first-person) --
// Posisi awal: di plaza depan gedung, menghadap ke pintu masuk lobi
// (menghadap -z), supaya tinggal jalan maju (W) untuk masuk ke Gedung 1.
const float WALK_START_X = 0.0f;
const float WALK_START_Z = 66.0f;
const float WALK_START_YAW = 0.0f;
float walkX = WALK_START_X;
float walkZ = WALK_START_Z;
float walkYaw = WALK_START_YAW; // derajat, 0 = menghadap -z
float walkPitch = 0.0f;         // derajat, menunduk/mendongak
const float WALK_EYE_HEIGHT = 1.75f; // tinggi mata di atas tanah
const float WALK_MOVE_SPEED = 2.2f;  // unit per tombol ditekan
const float WALK_TURN_SPEED = 3.0f;  // derajat per tombol ditekan

int lastMouseX, lastMouseY;
bool mouseDragging = false;

// -------------------------------------------------------------------------
// Struktur pohon: posisi, skala, tipe (0 = kerucut/pinus, 1 = bulat/rindang)
// -------------------------------------------------------------------------
struct Tree
{
    float x, z;
    float scale;
    int type;
    float rot; // rotasi acak agar tidak identik
};

std::vector<Tree> trees;
std::vector<Tree> bushes; // semak / tanaman hias kecil di taman depan

// Forward declarations for helpers used above
float getHeight(float x, float z);
void getTerrainNormal(float x, float z, float &nx, float &ny, float &nz);
float smoothStep(float edge0, float edge1, float x);
float clamp01(float v);
float rectPad(float x, float z, float cx, float cz, float halfW, float halfD, float margin);

// =========================================================================
//  UTIL: material & warna
// =========================================================================
void setColor(float r, float g, float b)
{
    GLfloat mat[] = {r, g, b, 1.0f};
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, mat);
    glColor3f(r, g, b);
}

// =========================================================================
//  GENERATOR POHON (posisi acak namun konsisten via seed tetap)
// =========================================================================
float frand(float lo, float hi)
{
    return lo + static_cast<float>(rand()) / RAND_MAX * (hi - lo);
}

bool inForbiddenZone(float x, float z)
{
    // Jangan taruh pohon di jalan, parkir, atau area gedung
    // Area gedung (sudah diperbesar & dimundurkan - lihat drawBuilding())
    if (x > -70.0f && x < 90.0f && z > -20.0f && z < 70.0f)
        return true;
    // Area parkir kiri
    if (x > -95.0f && x < -55.0f && z > -10.0f && z < 40.0f)
        return true;
    // Jalur jalan masuk & bundaran depan (sudah ikut dimundurkan)
    if (fabs(x) < 20.0f && z > 45.0f && z < 145.0f)
        return true;
    return false;
}

void generateVegetation()
{
    srand(2024); // seed tetap supaya layout konsisten tiap dijalankan

    // Sabuk pohon rapat di sekeliling lahan (meniru hutan di foto)
    for (int i = 0; i < 260; i++)
    {
        float x, z;
        // Pilih titik dekat tepi lahan (ring luar)
        float ang = frand(0.0f, 360.0f) * 3.14159265f / 180.0f;
        float r = frand(GROUND_SIZE * 0.55f, GROUND_SIZE * 0.98f);
        x = cosf(ang) * r;
        z = sinf(ang) * r;

        if (inForbiddenZone(x, z))
            continue;

        Tree t;
        t.x = x;
        t.z = z;
        t.scale = frand(0.8f, 1.6f);
        t.type = (rand() % 3 == 0) ? 0 : 1;
        t.rot = frand(0.0f, 360.0f);
        trees.push_back(t);
    }

    // Pohon-pohon tambahan yang lebih jarang, agak masuk ke dalam,
    // membentuk transisi hutan -> halaman terbuka
    for (int i = 0; i < 60; i++)
    {
        float x = frand(-GROUND_SIZE * 0.9f, GROUND_SIZE * 0.9f);
        float z = frand(-GROUND_SIZE * 0.9f, GROUND_SIZE * 0.9f);
        if (inForbiddenZone(x, z))
            continue;
        if (fabs(x) < 70.0f && fabs(z) < 90.0f && (rand() % 3 != 0))
            continue; // jarangkan dekat gedung

        Tree t;
        t.x = x;
        t.z = z;
        t.scale = frand(0.7f, 1.4f);
        t.type = (rand() % 3 == 0) ? 0 : 1;
        t.rot = frand(0.0f, 360.0f);
        trees.push_back(t);
    }

    // Semak / tanaman hias kecil di sekitar taman depan gedung & pulau jalan
    for (int i = 0; i < 40; i++)
    {
        float ang = frand(0.0f, 360.0f) * 3.14159265f / 180.0f;
        float r = frand(6.0f, 16.0f);
        Tree b;
        b.x = cosf(ang) * r;
        b.z = 95.0f + sinf(ang) * r; // sekitar pulau jalan bundar depan gedung
        b.scale = frand(0.3f, 0.5f);
        b.type = 1;
        b.rot = frand(0.0f, 360.0f);
        bushes.push_back(b);
    }
}

// =========================================================================
//  GAMBAR: Tanah dasar + rumput
// =========================================================================
void drawGround()
{
    const int GRID = 80;
    float step = (2.0f * GROUND_SIZE) / GRID;

    for (int gz = 0; gz < GRID; gz++)
    {
        glBegin(GL_TRIANGLE_STRIP);
        for (int gx = 0; gx <= GRID; gx++)
        {
            for (int row = 0; row < 2; row++)
            {
                float x = -GROUND_SIZE + gx * step;
                float z = -GROUND_SIZE + (gz + row) * step;
                float y = getHeight(x, z);

                float nx, ny, nz;
                getTerrainNormal(x, z, nx, ny, nz);
                glNormal3f(nx, ny, nz);

                float distHill = sqrtf(x * x + (z - 10.0f) * (z - 10.0f));
                float slopeFactor = smoothStep(60.0f, 160.0f, distHill);
                setColor(0.30f + slopeFactor * 0.10f,
                         0.62f - slopeFactor * 0.22f,
                         0.24f - slopeFactor * 0.08f);

                glVertex3f(x, y, z);
            }
        }
        glEnd();
    }
}

// =========================================================================
//  GAMBAR: satu segmen jalan lurus (persegi panjang) di bidang XZ
// =========================================================================
void drawRoadSegment(float cx, float cz, float length, float width, float angleDeg)
{
    const int SEG = 20;
    float rad = angleDeg * 3.14159265f / 180.0f;
    float dirX = sinf(rad), dirZ = cosf(rad);
    float perpX = cosf(rad), perpZ = -sinf(rad);

    setColor(0.30f, 0.30f, 0.32f);
    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i <= SEG; i++)
    {
        float t = -length / 2.0f + length * i / (float)SEG;
        float bx = cx + dirX * t, bz = cz + dirZ * t;
        for (int side = -1; side <= 1; side += 2)
        {
            float x = bx + perpX * width / 2.0f * side;
            float z = bz + perpZ * width / 2.0f * side;
            glVertex3f(x, getHeight(x, z) + 0.05f, z);
        }
    }
    glEnd();

    setColor(0.85f, 0.85f, 0.80f);
    int nDash = static_cast<int>(length / 6.0f);
    for (int i = 0; i < nDash; i++)
    {
        float t0 = -length / 2.0f + i * 6.0f + 1.5f, t1 = t0 + 3.0f;
        float x0 = cx + dirX * t0, z0 = cz + dirZ * t0;
        float x1 = cx + dirX * t1, z1 = cz + dirZ * t1;
        float y0 = getHeight(x0, z0) + 0.06f, y1 = getHeight(x1, z1) + 0.06f;
        glBegin(GL_QUADS);
        glVertex3f(x0 - perpX * 0.15f, y0, z0 - perpZ * 0.15f);
        glVertex3f(x0 + perpX * 0.15f, y0, z0 + perpZ * 0.15f);
        glVertex3f(x1 + perpX * 0.15f, y1, z1 + perpZ * 0.15f);
        glVertex3f(x1 - perpX * 0.15f, y1, z1 - perpZ * 0.15f);
        glEnd();
    }
}

// =========================================================================
//  GAMBAR: jalan melingkar (ring) - untuk drop-off / pulau taman depan gedung
// =========================================================================
void drawRoadRing(float cx, float cz, float innerR, float outerR)
{
    setColor(0.30f, 0.30f, 0.32f);
    const int seg = 64;
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= seg; i++)
    {
        float a = (float)i / seg * 2.0f * 3.14159265f;
        float xo = cx + cosf(a) * outerR, zo = cz + sinf(a) * outerR;
        float xi = cx + cosf(a) * innerR, zi = cz + sinf(a) * innerR;
        glVertex3f(xo, getHeight(xo, zo) + 0.05f, zo);
        glVertex3f(xi, getHeight(xi, zi) + 0.05f, zi);
    }
    glEnd();

    setColor(0.28f, 0.58f, 0.22f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(cx, getHeight(cx, cz) + 0.06f, cz);
    for (int i = 0; i <= seg; i++)
    {
        float a = (float)i / seg * 2.0f * 3.14159265f;
        float x = cx + cosf(a) * innerR, z = cz + sinf(a) * innerR;
        glVertex3f(x, getHeight(x, z) + 0.06f, z);
    }
    glEnd();
}

// =========================================================================
//  GAMBAR: area parkir (paving block abu muda + garis-garis slot)
// =========================================================================
void drawParkingLot(float cx, float cz, float w, float d)
{
    setColor(0.55f, 0.55f, 0.55f);
    glBegin(GL_QUADS);
    glVertex3f(cx - w / 2.0f, 0.015f, cz - d / 2.0f);
    glVertex3f(cx - w / 2.0f, 0.015f, cz + d / 2.0f);
    glVertex3f(cx + w / 2.0f, 0.015f, cz + d / 2.0f);
    glVertex3f(cx + w / 2.0f, 0.015f, cz - d / 2.0f);
    glEnd();

    // Garis-garis slot parkir
    setColor(1.0f, 1.0f, 1.0f);
    int slots = static_cast<int>(d / 4.0f);
    glLineWidth(2.0f);
    glBegin(GL_LINES);
    for (int i = 1; i < slots; i++)
    {
        float z = cz - d / 2.0f + i * 4.0f;
        glVertex3f(cx - w / 2.0f, 0.02f, z);
        glVertex3f(cx + w / 2.0f, 0.02f, z);
    }
    glEnd();
}

// =========================================================================
//  GAMBAR: jaringan jalan keseluruhan lahan
// =========================================================================
void drawRoads()
{
    // Jalan masuk utama dari arah luar menuju bundaran depan gedung.
    drawRoadSegment(0.0f, 105.0f, 70.0f, ROAD_WIDTH, 0.0f);

    // Bundaran drop-off di depan gedung
    drawRoadRing(0.0f, 70.0f, 9.0f, 19.0f);

    // Area parkir di kiri depan (sesuai render arsitek)
    drawParkingLot(-78.0f, 15.0f, PARKING_W, PARKING_D);
}

// =========================================================================
//  GAMBAR: pohon tunggal
// =========================================================================
void drawTree(const Tree &t)
{
    glPushMatrix();
    glTranslatef(t.x, 0.0f, t.z);
    glRotatef(t.rot, 0.0f, 1.0f, 0.0f);
    glScalef(t.scale, t.scale, t.scale);

    // Batang
    setColor(0.36f, 0.24f, 0.14f);
    GLUquadric *quad = gluNewQuadric();
    glPushMatrix();
    glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
    gluCylinder(quad, 0.45f, 0.35f, 3.2f, 8, 4);
    glPopMatrix();

    // Tajuk
    glTranslatef(0.0f, 3.2f, 0.0f);
    if (t.type == 0)
    {
        setColor(0.10f, 0.42f, 0.16f);
        for (int i = 0; i < 3; i++)
        {
            glPushMatrix();
            glTranslatef(0.0f, i * 1.6f, 0.0f);
            glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
            gluCylinder(quad, 1.6f - i * 0.35f, 0.1f, 2.0f, 10, 4);
            glPopMatrix();
        }
    }
    else
    {
        setColor(0.13f, 0.48f, 0.18f);
        glPushMatrix();
        glTranslatef(0.0f, 1.3f, 0.0f);
        glutSolidSphere(1.7, 12, 10);
        glPopMatrix();
        setColor(0.16f, 0.55f, 0.20f);
        glPushMatrix();
        glTranslatef(0.7f, 0.6f, 0.4f);
        glutSolidSphere(1.2, 10, 8);
        glPopMatrix();
        glPushMatrix();
        glTranslatef(-0.8f, 0.5f, -0.3f);
        glutSolidSphere(1.1, 10, 8);
        glPopMatrix();
    }
    gluDeleteQuadric(quad);
    glPopMatrix();
}

void drawBush(const Tree &b)
{
    glPushMatrix();
    glTranslatef(b.x, 0.3f, b.z);
    glScalef(b.scale, b.scale, b.scale);
    setColor(0.20f, 0.50f, 0.22f);
    glutSolidSphere(1.4, 10, 8);
    glPopMatrix();
}

void drawVegetation()
{
    for (size_t i = 0; i < trees.size(); i++)
        drawTree(trees[i]);
    for (size_t i = 0; i < bushes.size(); i++)
        drawBush(bushes[i]);
}

/*
 * =========================================================================
 *  GEDUNG FAKULTAS TEKNOLOGI INFORMASI (Tahap 2)
 * =========================================================================
 */

// -------------------------------------------------------------------------
// Palet warna gedung
// -------------------------------------------------------------------------
static const float WALL_R = 0.95f, WALL_G = 0.95f, WALL_B = 0.96f; // dinding putih
static const float TRIM_R = 0.10f, TRIM_G = 0.20f, TRIM_B = 0.75f; // list/bingkai biru
static const float ROOF_R = 0.86f, ROOF_G = 0.72f, ROOF_B = 0.70f; // atap pink pucat
static const float DOME_R = 0.55f, DOME_G = 0.42f, DOME_B = 0.20f; // kubah emas/perunggu
static const float DOME_DARK_R = 0.20f, DOME_DARK_G = 0.20f, DOME_DARK_B = 0.22f;
static const float GLASS_R = 0.55f, GLASS_G = 0.68f, GLASS_B = 0.72f; // kaca rotunda
static const float STONE_R = 0.36f, STONE_G = 0.30f, STONE_B = 0.24f; // batu alam

void drawBox(float cx, float cz, float w, float d, float baseY, float h,
             float r, float g, float b)
{
    float y0 = getHeight(cx, cz) + baseY;
    float y1 = y0 + h;
    float x0 = cx - w / 2.0f, x1 = cx + w / 2.0f;
    float z0 = cz - d / 2.0f, z1 = cz + d / 2.0f;

    setColor(r, g, b);

    glBegin(GL_QUADS);
    glNormal3f(0, 1, 0);
    glVertex3f(x0, y1, z0); glVertex3f(x0, y1, z1);
    glVertex3f(x1, y1, z1); glVertex3f(x1, y1, z0);
    glEnd();

    glBegin(GL_QUADS);
    glNormal3f(0, 0, 1);
    glVertex3f(x0, y0, z1); glVertex3f(x1, y0, z1);
    glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
    glNormal3f(0, 0, -1);
    glVertex3f(x1, y0, z0); glVertex3f(x0, y0, z0);
    glVertex3f(x0, y1, z0); glVertex3f(x1, y1, z0);
    glEnd();

    glBegin(GL_QUADS);
    glNormal3f(-1, 0, 0);
    glVertex3f(x0, y0, z0); glVertex3f(x0, y0, z1);
    glVertex3f(x0, y1, z1); glVertex3f(x0, y1, z0);
    glNormal3f(1, 0, 0);
    glVertex3f(x1, y0, z1); glVertex3f(x1, y0, z0);
    glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1);
    glEnd();
}

void drawBoxDoorFront(float cx, float cz, float w, float d, float baseY, float h,
                       float r, float g, float b,
                       float doorCX, float doorHalfW, float doorH)
{
    float y0 = getHeight(cx, cz) + baseY;
    float y1 = y0 + h;
    float x0 = cx - w / 2.0f, x1 = cx + w / 2.0f;
    float z0 = cz - d / 2.0f, z1 = cz + d / 2.0f;

    setColor(r, g, b);

    glBegin(GL_QUADS);
    glNormal3f(0, 1, 0);
    glVertex3f(x0, y1, z0); glVertex3f(x0, y1, z1);
    glVertex3f(x1, y1, z1); glVertex3f(x1, y1, z0);
    glEnd();

    if (doorHalfW > 0.0f)
    {
        float dx0 = doorCX - doorHalfW, dx1 = doorCX + doorHalfW;
        float dy1 = y0 + doorH;
        glBegin(GL_QUADS);
        glNormal3f(0, 0, 1);
        glVertex3f(x0, y0, z1); glVertex3f(dx0, y0, z1);
        glVertex3f(dx0, y1, z1); glVertex3f(x0, y1, z1);
        glVertex3f(dx1, y0, z1); glVertex3f(x1, y0, z1);
        glVertex3f(x1, y1, z1); glVertex3f(dx1, y1, z1);
        glVertex3f(dx0, dy1, z1); glVertex3f(dx1, dy1, z1);
        glVertex3f(dx1, y1, z1); glVertex3f(dx0, y1, z1);
        glEnd();
    }
    else
    {
        glBegin(GL_QUADS);
        glNormal3f(0, 0, 1);
        glVertex3f(x0, y0, z1); glVertex3f(x1, y0, z1);
        glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
        glEnd();
    }

    glBegin(GL_QUADS);
    glNormal3f(0, 0, -1);
    glVertex3f(x1, y0, z0); glVertex3f(x0, y0, z0);
    glVertex3f(x0, y1, z0); glVertex3f(x1, y1, z0);
    glEnd();

    glBegin(GL_QUADS);
    glNormal3f(-1, 0, 0);
    glVertex3f(x0, y0, z0); glVertex3f(x0, y0, z1);
    glVertex3f(x0, y1, z1); glVertex3f(x0, y1, z0);
    glNormal3f(1, 0, 0);
    glVertex3f(x1, y0, z1); glVertex3f(x1, y0, z0);
    glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1);
    glEnd();
}

void drawFloorTrim(float cx, float cz, float w, float d, float y, float thick)
{
    drawBox(cx, cz, w + 0.3f, d + 0.3f, y, thick, TRIM_R, TRIM_G, TRIM_B);
}

void drawCornerPillar(float x, float z, float baseY, float h, float thick)
{
    drawBox(x, z, thick, thick, baseY, h, TRIM_R, TRIM_G, TRIM_B);
}

void drawArcWall(float cx, float cz, float radius, float startDeg, float endDeg,
                  float baseY, float height, float r, float g, float b, int segs = 20)
{
    const float D2R = 3.14159265f / 180.0f;
    setColor(r, g, b);
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= segs; i++)
    {
        float a = (startDeg + (endDeg - startDeg) * i / (float)segs) * D2R;
        float x = cx + cosf(a) * radius;
        float z = cz + sinf(a) * radius;
        float y0 = getHeight(x, z) + baseY;
        float y1 = y0 + height;
        glNormal3f(cosf(a), 0.0f, sinf(a));
        glVertex3f(x, y0, z);
        glVertex3f(x, y1, z);
    }
    glEnd();
}

void drawArcBand(float cx, float cz, float innerR, float outerR,
                  float startDeg, float endDeg, float y, float r, float g, float b, int segs = 20)
{
    const float D2R = 3.14159265f / 180.0f;
    setColor(r, g, b);
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= segs; i++)
    {
        float a = (startDeg + (endDeg - startDeg) * i / (float)segs) * D2R;
        float xo = cx + cosf(a) * outerR, zo = cz + sinf(a) * outerR;
        float xi = cx + cosf(a) * innerR, zi = cz + sinf(a) * innerR;
        glNormal3f(0, 1, 0);
        glVertex3f(xo, getHeight(xo, zo) + y, zo);
        glVertex3f(xi, getHeight(xi, zi) + y, zi);
    }
    glEnd();
}

void drawArcEndCap(float cx, float cz, float innerR, float outerR, float deg,
                    float baseY, float height, float r, float g, float b)
{
    const float D2R = 3.14159265f / 180.0f;
    float a = deg * D2R;
    float xo = cx + cosf(a) * outerR, zo = cz + sinf(a) * outerR;
    float xi = cx + cosf(a) * innerR, zi = cz + sinf(a) * innerR;
    float y0 = getHeight(cx, cz) + baseY;
    float y1 = y0 + height;
    setColor(r, g, b);
    glBegin(GL_QUADS);
    glNormal3f(-sinf(a), 0, cosf(a));
    glVertex3f(xi, y0, zi); glVertex3f(xo, y0, zo);
    glVertex3f(xo, y1, zo); glVertex3f(xi, y1, zi);
    glEnd();
}

void drawCurvedFloorBlock(float cx, float cz, float radius, float depth,
                           float startDeg, float endDeg, float baseY,
                           int floors, float floorH)
{
    float totalH = floors * floorH;
    float outerR = radius;
    float innerR = radius - depth;

    drawArcWall(cx, cz, outerR, startDeg, endDeg, baseY, totalH, WALL_R, WALL_G, WALL_B);
    drawArcWall(cx, cz, innerR, startDeg, endDeg, baseY, totalH, WALL_R * 0.9f, WALL_G * 0.9f, WALL_B * 0.9f);

    for (int i = 0; i <= floors; i++)
        drawArcBand(cx, cz, outerR - 0.1f, outerR + 0.35f, startDeg, endDeg,
                    baseY + i * floorH - 0.15f, TRIM_R, TRIM_G, TRIM_B);

    drawArcEndCap(cx, cz, innerR, outerR, startDeg, baseY, totalH, WALL_R, WALL_G, WALL_B);
    drawArcEndCap(cx, cz, innerR, outerR, endDeg, baseY, totalH, WALL_R, WALL_G, WALL_B);

    drawArcBand(cx, cz, innerR - 0.6f, outerR + 0.6f, startDeg, endDeg,
                baseY + totalH, ROOF_R, ROOF_G, ROOF_B);
}

void drawFloorBlock(float cx, float cz, float w, float d, float baseY,
                     int floors, float floorH,
                     float doorCX = 0.0f, float doorHalfW = 0.0f, float doorH = 0.0f)
{
    float totalH = floors * floorH;

    drawBoxDoorFront(cx, cz, w, d, baseY, totalH, WALL_R, WALL_G, WALL_B,
                      doorCX, doorHalfW, doorH);

    for (int i = 0; i <= floors; i++)
        drawFloorTrim(cx, cz, w, d, baseY + i * floorH - 0.15f, 0.45f);

    float hx = w / 2.0f - 0.4f, hz = d / 2.0f - 0.4f;
    drawCornerPillar(cx - hx, cz - hz, baseY, totalH, 0.8f);
    drawCornerPillar(cx - hx, cz + hz, baseY, totalH, 0.8f);
    drawCornerPillar(cx + hx, cz - hz, baseY, totalH, 0.8f);
    drawCornerPillar(cx + hx, cz + hz, baseY, totalH, 0.8f);

    drawBox(cx, cz, w + 0.6f, d + 0.6f, baseY + totalH, 0.6f, ROOF_R, ROOF_G, ROOF_B);
}

void drawBigBlueFrame(float cx, float cz, float w, float d, float baseY,
                       float h, int side)
{
    float thick = 1.4f;
    drawBox(cx, cz, w + thick * 1.5f, d + thick * 1.5f,
            baseY + h - thick * 1.6f, thick * 1.6f, TRIM_R, TRIM_G, TRIM_B);

    float edgeX = cx + side * (w / 2.0f - thick * 0.3f);
    drawBox(edgeX, cz, thick * 2.2f, d + thick * 1.5f, baseY, h,
            TRIM_R, TRIM_G, TRIM_B);
}

void drawRetainingWall(float x0, float x1, float z, float height)
{
    const int seg = 24;
    setColor(STONE_R, STONE_G, STONE_B);
    glBegin(GL_QUADS);
    for (int i = 0; i < seg; i++)
    {
        float t0 = x0 + (x1 - x0) * i / seg;
        float t1 = x0 + (x1 - x0) * (i + 1) / seg;
        float y0 = getHeight(t0, z);
        float y1 = getHeight(t1, z);
        glNormal3f(0.0f, 0.0f, 1.0f);
        glVertex3f(t0, y0 - height, z);
        glVertex3f(t1, y1 - height, z);
        glVertex3f(t1, y1, z);
        glVertex3f(t0, y0, z);
    }
    glEnd();

    glDisable(GL_LIGHTING);
    setColor(0.20f, 0.16f, 0.12f);
    glLineWidth(1.2f);
    for (int row = 1; row < 5; row++)
    {
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= seg; i++)
        {
            float t = x0 + (x1 - x0) * i / seg;
            float y = getHeight(t, z) - height * row / 5.0f;
            glVertex3f(t, y + 0.02f, z + 0.02f);
        }
        glEnd();
    }
    glEnable(GL_LIGHTING);
}

void drawRotunda(float cx, float cz, float baseY, float radius, float wallH)
{
    float groundY = getHeight(cx, cz) + baseY;
    GLUquadric *quad = gluNewQuadric();
    gluQuadricNormals(quad, GLU_SMOOTH);

    setColor(GLASS_R, GLASS_G, GLASS_B);
    glPushMatrix();
    glTranslatef(cx, groundY, cz);
    glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
    gluCylinder(quad, radius, radius, wallH, 24, 4);
    glPopMatrix();

    setColor(0.98f, 0.98f, 0.98f);
    int nCol = 12;
    for (int i = 0; i < nCol; i++)
    {
        float a = (float)i / nCol * 2.0f * 3.14159265f;
        float px = cx + cosf(a) * radius;
        float pz = cz + sinf(a) * radius;
        drawBox(px, pz, 0.6f, 0.6f, baseY, wallH, 0.98f, 0.98f, 0.98f);
    }

    setColor(0.95f, 0.95f, 0.95f);
    glPushMatrix();
    glTranslatef(cx, groundY + wallH, cz);
    glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
    gluCylinder(quad, radius + 0.8f, radius + 0.8f, 0.5f, 24, 1);
    glPopMatrix();

    setColor(DOME_DARK_R, DOME_DARK_G, DOME_DARK_B);
    glPushMatrix();
    glTranslatef(cx, groundY + wallH + 0.3f, cz);
    glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
    gluCylinder(quad, radius + 0.3f, radius, 0.5f, 24, 1);
    glPopMatrix();

    int domeSteps = 10;
    float domeH = radius * 0.65f;
    const float halfPi = 3.14159265f / 2.0f;
    for (int i = 0; i < domeSteps; i++)
    {
        float theta0 = (float)i / domeSteps * halfPi;
        float theta1 = (float)(i + 1) / domeSteps * halfPi;
        float r0 = radius * cosf(theta0);
        float r1 = radius * cosf(theta1);
        float y0 = domeH * sinf(theta0);
        float y1 = domeH * sinf(theta1);
        if (i % 2 == 0)
            setColor(DOME_R, DOME_G, DOME_B);
        else
            setColor(DOME_R * 0.75f, DOME_G * 0.75f, DOME_B * 0.75f);
        glPushMatrix();
        glTranslatef(cx, groundY + wallH + 0.8f + y0, cz);
        glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
        gluCylinder(quad, r0, r1, y1 - y0, 24, 1);
        glPopMatrix();
    }
    setColor(DOME_DARK_R, DOME_DARK_G, DOME_DARK_B);
    glPushMatrix();
    glTranslatef(cx, groundY + wallH + 0.8f + domeH, cz);
    glutSolidSphere(radius * 0.05f, 10, 8);
    glPopMatrix();

    gluDeleteQuadric(quad);
}

void drawEntranceGlobe(float cx, float cz)
{
    float y = getHeight(cx, cz);

    setColor(0.92f, 0.92f, 0.92f);
    drawBox(cx, cz, 1.2f, 1.2f, 0.0f, 1.0f, 0.92f, 0.92f, 0.92f);

    setColor(0.72f, 0.60f, 0.35f);
    glPushMatrix();
    glTranslatef(cx, y + 2.1f, cz);
    glutSolidSphere(1.4f, 20, 16);
    glPopMatrix();
}

void drawSignage(float cx, float cz, float y, const char *text)
{
    setColor(1.0f, 1.0f, 1.0f);
    glDisable(GL_LIGHTING);
    glRasterPos3f(cx, y, cz);
    for (const char *c = text; *c != '\0'; c++)
        glutBitmapCharacter(GLUT_BITMAP_HELVETICA_18, *c);
    glEnable(GL_LIGHTING);
}

void drawWalkway(float cx, float cz, float w, float d, float baseY, float h)
{
    drawBox(cx, cz, w, d, baseY, h, WALL_R, WALL_G, WALL_B);
    drawFloorTrim(cx, cz, w, d, baseY + h - 0.2f, 0.4f);
    drawBox(cx, cz, w + 0.4f, d + 0.4f, baseY + h, 0.4f, ROOF_R, ROOF_G, ROOF_B);
}

void drawEntranceCanopy(float cx, float cz, float w, float d, float baseY, float h)
{
    drawBox(cx, cz, w, d, baseY + h, 0.4f, WALL_R, WALL_G, WALL_B);

    GLUquadric *quad = gluNewQuadric();
    gluQuadricNormals(quad, GLU_SMOOTH);
    setColor(0.92f, 0.92f, 0.92f);
    int nPillar = 5;
    for (int i = 0; i < nPillar; i++)
    {
        float px = cx - w / 2.0f + w * i / (float)(nPillar - 1);
        for (int s = -1; s <= 1; s += 2)
        {
            float pz = cz + s * (d / 2.0f - 0.6f);
            float y0 = getHeight(px, pz) + baseY;
            glPushMatrix();
            glTranslatef(px, y0, pz);
            glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
            gluCylinder(quad, 0.5f, 0.5f, h, 12, 2);
            glPopMatrix();
        }
    }
    gluDeleteQuadric(quad);
}

void drawQuarterDome(float cx, float cz, float radius, float startDeg, float endDeg,
                     float baseY, float domeH, int archSteps = 12, int ringSteps = 6)
{
    const float D2R = 3.14159265f / 180.0f;
    const float halfPi = 3.14159265f / 2.0f;
    float gy = getHeight(cx, cz);

    for (int ring = 0; ring < ringSteps; ring++)
    {
        float theta0 = (float)ring / ringSteps * halfPi;
        float theta1 = (float)(ring + 1) / ringSteps * halfPi;
        float r0 = radius * cosf(theta0);
        float r1 = radius * cosf(theta1);
        float y0 = gy + baseY + domeH * sinf(theta0);
        float y1 = gy + baseY + domeH * sinf(theta1);

        if (ring % 2 == 0)
            setColor(DOME_R, DOME_G, DOME_B);
        else
            setColor(DOME_R * 0.75f, DOME_G * 0.75f, DOME_B * 0.75f);

        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= archSteps; i++)
        {
            float a = (startDeg + (endDeg - startDeg) * i / (float)archSteps) * D2R;
            float ca = cosf(a), sa = sinf(a);
            glNormal3f(ca * cosf(theta0), sinf(theta0), sa * cosf(theta0));
            glVertex3f(cx + ca * r0, y0, cz + sa * r0);
            glNormal3f(ca * cosf(theta1), sinf(theta1), sa * cosf(theta1));
            glVertex3f(cx + ca * r1, y1, cz + sa * r1);
        }
        glEnd();
    }
}

void drawLobbyTower(float cx, float cz, float radius, float startDeg, float baseY, float wallH)
{
    float endDeg = startDeg + 90.0f;

    drawArcWall(cx, cz, radius, startDeg, endDeg, baseY, wallH, GLASS_R, GLASS_G, GLASS_B, 16);
    drawArcEndCap(cx, cz, 0.0f, radius, startDeg, baseY, wallH, WALL_R, WALL_G, WALL_B);
    drawArcEndCap(cx, cz, 0.0f, radius, endDeg, baseY, wallH, WALL_R, WALL_G, WALL_B);

    drawArcBand(cx, cz, radius - 0.3f, radius + 0.6f, startDeg, endDeg,
                baseY + wallH, 0.95f, 0.95f, 0.95f, 16);

    drawQuarterDome(cx, cz, radius * 0.95f, startDeg, endDeg,
                    baseY + wallH + 0.3f, radius * 0.6f);
}

void drawStairs(float cx, float z0, float z1, float width, int nSteps)
{
    float stepD = (z1 - z0) / (float)nSteps;
    for (int i = 0; i < nSteps; i++)
    {
        float za = z0 + i * stepD;
        float zb = za + stepD;
        float y = getHeight(cx, z0) - i * 0.55f + 0.05f;

        setColor(0.72f, 0.72f, 0.72f);
        glBegin(GL_QUADS);
        glNormal3f(0, 1, 0);
        glVertex3f(cx - width / 2.0f, y, za);
        glVertex3f(cx - width / 2.0f, y, zb);
        glVertex3f(cx + width / 2.0f, y, zb);
        glVertex3f(cx + width / 2.0f, y, za);
        glEnd();

        setColor(0.55f, 0.55f, 0.55f);
        glBegin(GL_QUADS);
        glNormal3f(0, 0, 1);
        glVertex3f(cx - width / 2.0f, y - 0.55f, zb);
        glVertex3f(cx + width / 2.0f, y - 0.55f, zb);
        glVertex3f(cx + width / 2.0f, y, zb);
        glVertex3f(cx - width / 2.0f, y, zb);
        glEnd();
    }
}

// =========================================================================
//  GEDUNG UTUH
// =========================================================================
void drawBuilding()
{
    float floorH = 4.6f;

    drawFloorBlock(0.0f, 29.0f, 72.0f, 34.0f, 0.0f, 4, floorH,
                   /*doorCX=*/0.0f, /*doorHalfW=*/3.0f, /*doorH=*/4.0f);
    drawBigBlueFrame(0.0f, 29.0f, 72.0f, 34.0f, 0.0f, floorH * 4, +1);

    drawFloorBlock(63.0f, 33.5f, 42.0f, 29.0f, 0.0f, 2, floorH);
    drawBigBlueFrame(63.0f, 33.5f, 42.0f, 29.0f, 0.0f, floorH * 2, -1);

    drawWalkway(39.0f, 33.0f, 6.0f, 16.0f, 0.0f, floorH * 2.0f);

    drawFloorBlock(0.0f, -1.0f, 91.0f, 14.0f, 0.0f, 1, floorH * 1.3f);

    drawWalkway(0.0f, 9.0f, 10.0f, 6.0f, 0.0f, floorH);

    drawRotunda(-39.0f, 32.0f, 0.0f, 21.0f, floorH * 4.0f);

    drawEntranceCanopy(-18.0f, 50.5f, 60.0f, 23.0f, 0.0f, floorH * 1.2f);

    drawRotunda(-8.0f, 53.0f, floorH * 1.2f + 0.4f, 6.0f, 2.0f);

    drawEntranceGlobe(0.0f, 47.0f);

    drawRetainingWall(-40.0f, 95.0f, 63.0f, 3.5f);

    drawStairs(84.0f, 19.0f, -5.0f, 9.0f, 8);

    drawSignage(-24.0f, 59.0f, getHeight(0.0f, 59.0f) + floorH * 1.2f + 0.6f,
                "FAKULTAS TEKNOLOGI INFORMASI");
}

/*
 * =========================================================================
 *  INTERIOR LOBBY (Tahap 3) - diadaptasi dari scene "Lobby FTI UKSW"
 * =========================================================================
 *  Ruangan ini ditempatkan PERSIS di balik lubang pintu pada fasad depan
 *  blok utama (lihat drawFloorBlock(0,29,...,doorCX=0,doorHalfW=3,...)
 *  di drawBuilding() di atas: fasad depan ada di z = 29 + 34/2 = 46,
 *  dengan lubang pintu selebar 6 unit di x = -3..3).
 *
 *  Semua koordinat di bawah memakai SISTEM DUNIA YANG SAMA dengan
 *  kampus (bukan sistem lokal terpisah), jadi lobby ini tersambung
 *  langsung tanpa perlu "pindah scene": pemain tinggal berjalan lurus
 *  melewati celah pintu untuk masuk.
 * -------------------------------------------------------------------------
 */
const float LOBBY_HALF_W  = 8.6f;   // lebar interior lobby (X: -8.6..8.6)
const float LOBBY_FRONT_Z = 46.0f;  // sama persis dgn fasad depan blok utama
const float LOBBY_BACK_Z  = 26.5f;  // dinding belakang ruang lobby
const float LOBBY_HEIGHT  = 4.2f;   // muat di bawah plafon lantai 1 (floorH=4.6)
const float DOOR_HALF_W   = 2.8f;   // sedikit lebih sempit dari lubang pintu (3.0)
float lobbyFloorY = 16.0f;          // diisi ulang di main() via getHeight()

// Kotak generik yang didefinisikan lewat pusat & ukuran penuh (dipakai
// untuk furnitur interior: lantai, dinding, pilar, meja resepsionis, dll)
void drawBoxCentered(float cx, float cy, float cz, float w, float h, float d,
                      float r, float g, float b)
{
    float x0 = cx - w / 2, x1 = cx + w / 2;
    float y0 = cy - h / 2, y1 = cy + h / 2;
    float z0 = cz - d / 2, z1 = cz + d / 2;

    setColor(r, g, b);
    glBegin(GL_QUADS);
        glNormal3f(0, 0, 1);
        glVertex3f(x0, y0, z1); glVertex3f(x1, y0, z1);
        glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
        glNormal3f(0, 0, -1);
        glVertex3f(x1, y0, z0); glVertex3f(x0, y0, z0);
        glVertex3f(x0, y1, z0); glVertex3f(x1, y1, z0);
        glNormal3f(-1, 0, 0);
        glVertex3f(x0, y0, z0); glVertex3f(x0, y0, z1);
        glVertex3f(x0, y1, z1); glVertex3f(x0, y1, z0);
        glNormal3f(1, 0, 0);
        glVertex3f(x1, y0, z1); glVertex3f(x1, y0, z0);
        glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1);
        glNormal3f(0, 1, 0);
        glVertex3f(x0, y1, z1); glVertex3f(x1, y1, z1);
        glVertex3f(x1, y1, z0); glVertex3f(x0, y1, z0);
        glNormal3f(0, -1, 0);
        glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0);
        glVertex3f(x1, y0, z1); glVertex3f(x0, y0, z1);
    glEnd();
}

// Silinder berdiri sepanjang sumbu Y (dipakai utk pilar & tiang tangga)
void drawCylinderY(float cx, float baseY, float cz, float radius, float height, int slices = 20)
{
    glPushMatrix();
    glTranslatef(cx, baseY, cz);
    glRotatef(-90, 1, 0, 0);
    GLUquadric *q = gluNewQuadric();
    gluQuadricNormals(q, GLU_SMOOTH);
    gluCylinder(q, radius, radius, height, slices, 1);
    glPushMatrix();
        glTranslatef(0, 0, height);
        gluDisk(q, 0, radius, slices, 1);
    glPopMatrix();
    gluQuadricOrientation(q, GLU_INSIDE);
    gluDisk(q, 0, radius, slices, 1);
    gluDeleteQuadric(q);
    glPopMatrix();
}

// Lantai keramik lobby (kotak-kotak abu-abu selang-seling)
void drawHallFloor()
{
    int tiles = 20;
    float tileSize = (LOBBY_FRONT_Z - LOBBY_BACK_Z) / tiles;
    int nx = static_cast<int>((LOBBY_HALF_W * 2.0f) / tileSize) + 1;

    glBegin(GL_QUADS);
    glNormal3f(0, 1, 0);
    for (int ix = 0; ix < nx; ix++)
    {
        for (int iz = 0; iz < tiles; iz++)
        {
            float x0 = -LOBBY_HALF_W + ix * tileSize;
            float z0 = LOBBY_BACK_Z + iz * tileSize;
            if (x0 + tileSize > LOBBY_HALF_W) continue;

            bool even = ((ix + iz) % 2 == 0);
            if (even) glColor3f(0.74f, 0.74f, 0.74f);
            else      glColor3f(0.56f, 0.56f, 0.56f);

            glVertex3f(x0,            lobbyFloorY + 0.02f, z0);
            glVertex3f(x0 + tileSize, lobbyFloorY + 0.02f, z0);
            glVertex3f(x0 + tileSize, lobbyFloorY + 0.02f, z0 + tileSize);
            glVertex3f(x0,            lobbyFloorY + 0.02f, z0 + tileSize);
        }
    }
    glEnd();
    glColor3f(1, 1, 1);
}

void drawHallCeiling()
{
    setColor(0.95f, 0.95f, 0.95f);
    glBegin(GL_QUADS);
    glNormal3f(0, -1, 0);
    glVertex3f(-LOBBY_HALF_W, lobbyFloorY + LOBBY_HEIGHT, LOBBY_BACK_Z);
    glVertex3f( LOBBY_HALF_W, lobbyFloorY + LOBBY_HEIGHT, LOBBY_BACK_Z);
    glVertex3f( LOBBY_HALF_W, lobbyFloorY + LOBBY_HEIGHT, LOBBY_FRONT_Z);
    glVertex3f(-LOBBY_HALF_W, lobbyFloorY + LOBBY_HEIGHT, LOBBY_FRONT_Z);
    glEnd();
}

// Dinding kiri, kanan & belakang interior. Dinding DEPAN sengaja tidak
// digambar ulang di sini karena fasad depan blok utama (drawBoxDoorFront
// di drawBuilding()) sudah berfungsi sebagai dinding depan lobby, lengkap
// dengan lubang pintunya.
void drawHallWalls()
{
    float wallThk = 0.2f;
    float d = LOBBY_FRONT_Z - LOBBY_BACK_Z;
    float midZ = (LOBBY_FRONT_Z + LOBBY_BACK_Z) / 2.0f;
    float midY = lobbyFloorY + LOBBY_HEIGHT / 2.0f;

    setColor(0.90f, 0.88f, 0.82f);
    drawBoxCentered(-LOBBY_HALF_W - wallThk / 2, midY, midZ, wallThk, LOBBY_HEIGHT, d,
                    0.90f, 0.88f, 0.82f);
    drawBoxCentered( LOBBY_HALF_W + wallThk / 2, midY, midZ, wallThk, LOBBY_HEIGHT, d,
                    0.90f, 0.88f, 0.82f);
    drawBoxCentered(0.0f, midY, LOBBY_BACK_Z - wallThk / 2, LOBBY_HALF_W * 2, LOBBY_HEIGHT, wallThk,
                    0.90f, 0.88f, 0.82f);
}

// Satu daun pintu interior (kayu coklat) lengkap bingkai & gagang, dipakai
// sebagai pintu-pintu ruangan lain di sekitar lobby (dekoratif).
void drawHallDoorPanel(float cx, float cy, float cz, float width, float height,
                        float thickness, float rotYdeg)
{
    glPushMatrix();
    glTranslatef(cx, cy, cz);
    glRotatef(rotYdeg, 0, 1, 0);

    setColor(0.22f, 0.13f, 0.07f);
    drawBoxCentered(0, 0, 0, width + 0.14f, height + 0.14f, thickness * 0.6f,
                    0.22f, 0.13f, 0.07f);

    setColor(0.45f, 0.28f, 0.15f);
    drawBoxCentered(0, 0, 0, width, height, thickness, 0.45f, 0.28f, 0.15f);

    setColor(0.40f, 0.24f, 0.13f);
    drawBoxCentered(0,  height * 0.22f, thickness * 0.55f, width * 0.7f, height * 0.35f, thickness * 0.15f,
                    0.40f, 0.24f, 0.13f);
    drawBoxCentered(0, -height * 0.22f, thickness * 0.55f, width * 0.7f, height * 0.35f, thickness * 0.15f,
                    0.40f, 0.24f, 0.13f);

    setColor(0.85f, 0.75f, 0.35f);
    drawBoxCentered(width * 0.35f, 0, thickness * 0.55f + 0.03f, 0.05f, 0.18f, 0.05f,
                    0.85f, 0.75f, 0.35f);

    glPopMatrix();
}

void drawHallDoors()
{
    const float doorW = 1.3f, doorH = 2.3f, doorThk = 0.12f;
    const float doorCenterY = lobbyFloorY + doorH / 2.0f;

    // 2 pintu di dinding belakang lobby
    drawHallDoorPanel(-3.2f, doorCenterY, LOBBY_BACK_Z + 0.15f, doorW, doorH, doorThk, 0.0f);
    drawHallDoorPanel( 3.2f, doorCenterY, LOBBY_BACK_Z + 0.15f, doorW, doorH, doorThk, 0.0f);

    // 2 pintu di dinding kiri
    drawHallDoorPanel(-LOBBY_HALF_W + 0.15f, doorCenterY, 31.5f, doorW, doorH, doorThk, 90.0f);
    drawHallDoorPanel(-LOBBY_HALF_W + 0.15f, doorCenterY, 41.5f, doorW, doorH, doorThk, 90.0f);

    // 2 pintu di dinding kanan
    drawHallDoorPanel(LOBBY_HALF_W - 0.15f, doorCenterY, 31.5f, doorW, doorH, doorThk, -90.0f);
    drawHallDoorPanel(LOBBY_HALF_W - 0.15f, doorCenterY, 41.5f, doorW, doorH, doorThk, -90.0f);
}

// Meja resepsionis + panel signage biru di belakangnya
void drawHallDesk()
{
    float dx = 0.0f, dz = 29.5f;

    setColor(0.35f, 0.22f, 0.15f);
    drawBoxCentered(dx, lobbyFloorY + 0.55f, dz, 4.0f, 1.1f, 0.8f, 0.35f, 0.22f, 0.15f);

    setColor(0.92f, 0.92f, 0.90f);
    drawBoxCentered(dx, lobbyFloorY + 1.13f, dz, 4.2f, 0.06f, 0.9f, 0.92f, 0.92f, 0.90f);

    setColor(0.10f, 0.35f, 0.65f);
    drawBoxCentered(dx, lobbyFloorY + 2.6f, dz - 0.55f, 3.6f, 1.4f, 0.08f, 0.10f, 0.35f, 0.65f);
}

// Teks timbul "FTI UKSW" di panel signage meja resepsionis
void drawHallSignageText()
{
    glDisable(GL_LIGHTING);
    glColor3f(1.0f, 1.0f, 1.0f);
    glPushMatrix();
        glTranslatef(-0.95f, lobbyFloorY + 3.0f, 28.9f);
        glScalef(0.006f, 0.006f, 0.006f);
        const char *text = "FTI  UKSW";
        for (const char *c = text; *c; c++)
            glutStrokeCharacter(GLUT_STROKE_ROMAN, *c);
    glPopMatrix();
    glEnable(GL_LIGHTING);
}

// Pilar-pilar dekoratif lobby
void drawHallColumns()
{
    setColor(0.93f, 0.93f, 0.90f);
    float positions[4][2] = {
        { -6.0f, 38.0f }, { 6.0f, 38.0f }, { -6.0f, 32.0f }, { 6.0f, 32.0f }
    };
    for (auto &p : positions)
        drawCylinderY(p[0], lobbyFloorY, p[1], 0.35f, LOBBY_HEIGHT, 20);
}

// Satu anak tangga melengkung (potongan cincin) - dipakai tangga spiral
void drawHallArcStep(float cx, float cz, float innerR, float outerR,
                      float angleStartDeg, float angleEndDeg,
                      float y0, float y1, int segments = 6)
{
    float aStart = angleStartDeg * 3.14159265f / 180.0f;
    float aEnd   = angleEndDeg   * 3.14159265f / 180.0f;

    glBegin(GL_QUAD_STRIP);
    glNormal3f(0, 1, 0);
    for (int i = 0; i <= segments; i++)
    {
        float t = aStart + (aEnd - aStart) * i / segments;
        float xi = cx + cosf(t) * innerR, zi = cz + sinf(t) * innerR;
        float xo = cx + cosf(t) * outerR, zo = cz + sinf(t) * outerR;
        glVertex3f(xi, y1, zi);
        glVertex3f(xo, y1, zo);
    }
    glEnd();

    glBegin(GL_QUAD_STRIP);
    glNormal3f(0, -1, 0);
    for (int i = segments; i >= 0; i--)
    {
        float t = aStart + (aEnd - aStart) * i / segments;
        float xi = cx + cosf(t) * innerR, zi = cz + sinf(t) * innerR;
        float xo = cx + cosf(t) * outerR, zo = cz + sinf(t) * outerR;
        glVertex3f(xi, y0, zi);
        glVertex3f(xo, y0, zo);
    }
    glEnd();

    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= segments; i++)
    {
        float t = aStart + (aEnd - aStart) * i / segments;
        float x = cx + cosf(t) * outerR, z = cz + sinf(t) * outerR;
        glNormal3f(cosf(t), 0, sinf(t));
        glVertex3f(x, y0, z);
        glVertex3f(x, y1, z);
    }
    glEnd();

    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= segments; i++)
    {
        float t = aStart + (aEnd - aStart) * i / segments;
        float x = cx + cosf(t) * innerR, z = cz + sinf(t) * innerR;
        glNormal3f(-cosf(t), 0, -sinf(t));
        glVertex3f(x, y1, z);
        glVertex3f(x, y0, z);
    }
    glEnd();

    float angles[2] = { aStart, aEnd };
    for (int k = 0; k < 2; k++)
    {
        float ang = angles[k];
        float xi = cx + cosf(ang) * innerR, zi = cz + sinf(ang) * innerR;
        float xo = cx + cosf(ang) * outerR, zo = cz + sinf(ang) * outerR;
        glBegin(GL_QUADS);
        glNormal3f(sinf(ang), 0, -cosf(ang));
        glVertex3f(xi, y0, zi);
        glVertex3f(xo, y0, zo);
        glVertex3f(xo, y1, zo);
        glVertex3f(xi, y1, zi);
        glEnd();
    }
}

// Tangga spiral putih di tengah lobby (murni dekoratif, tanpa kolisi
// terpisah - sama seperti pada scene lobby aslinya)
void drawHallStaircase()
{
    const float cx = 0.0f;
    const float cz = 36.0f; // pusat ruang lobby (tengah antara depan & belakang)
    const float innerR = 0.75f;
    const float outerR = 3.2f;

    const int   steps     = 20;
    const float stepH     = 0.14f;
    const float totalAngle = 250.0f;
    const float stepAngle  = totalAngle / steps;

    setColor(0.95f, 0.95f, 0.95f);
    for (int i = 0; i < steps; i++)
    {
        float angleStart = i * stepAngle;
        float angleEnd   = (i + 1) * stepAngle;
        float y0 = lobbyFloorY + i * stepH;
        float y1 = lobbyFloorY + (i + 1) * stepH;
        drawHallArcStep(cx, cz, innerR, outerR, angleStart, angleEnd, y0, y1, 6);
    }

    setColor(0.95f, 0.95f, 0.95f);
    drawCylinderY(cx, lobbyFloorY, cz, innerR * 0.7f, steps * stepH + 0.8f, 20);

    setColor(0.95f, 0.95f, 0.95f);
    const float railGap = 0.75f;
    for (int i = 0; i < steps; i++)
    {
        float angleStart = i * stepAngle;
        float angleEnd   = (i + 1) * stepAngle;
        float railY0 = lobbyFloorY + (i + 1) * stepH + railGap;
        float railY1 = railY0 + 0.05f;
        drawHallArcStep(cx, cz, outerR - 0.06f, outerR, angleStart, angleEnd, railY0, railY1, 6);

        float angMid = angleStart * 3.14159265f / 180.0f;
        float bx = cx + cosf(angMid) * (outerR - 0.03f);
        float bz = cz + sinf(angMid) * (outerR - 0.03f);
        drawCylinderY(bx, lobbyFloorY + i * stepH, bz, 0.03f, railY0 - (lobbyFloorY + i * stepH), 8);
    }
}

// Lampu plafon (dekorasi, bukan sumber cahaya dinamis)
void drawHallCeilingLamps()
{
    glDisable(GL_LIGHTING);
    glColor3f(1.0f, 0.97f, 0.85f);
    float lampPos[6][2] = {
        {-4.0f, 34.0f}, {4.0f, 34.0f}, {-4.0f, 38.0f}, {4.0f, 38.0f}, {-4.0f, 42.0f}, {4.0f, 42.0f}
    };
    for (auto &p : lampPos)
        drawBoxCentered(p[0], lobbyFloorY + LOBBY_HEIGHT - 0.05f, p[1], 1.2f, 0.08f, 1.2f,
                        1.0f, 0.95f, 0.8f);
    glEnable(GL_LIGHTING);
}

// Menggambar seluruh interior lobby (dipanggil dari display())
void drawHallScene()
{
    drawHallFloor();
    drawHallCeiling();
    drawHallWalls();
    drawHallDoors();
    drawHallColumns();
    drawHallDesk();
    drawHallSignageText();
    drawHallStaircase();
    drawHallCeilingLamps();
}

// =========================================================================
//  Pencahayaan
// =========================================================================
void setupLighting()
{
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHT1);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_NORMALIZE);
    glShadeModel(GL_SMOOTH);

    GLfloat lightPos[] = {80.0f, 150.0f, 60.0f, 1.0f};
    GLfloat lightAmb[] = {0.35f, 0.35f, 0.35f, 1.0f};
    GLfloat lightDiff[] = {0.9f, 0.9f, 0.85f, 1.0f};
    GLfloat lightSpec[] = {0.3f, 0.3f, 0.3f, 1.0f};

    glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
    glLightfv(GL_LIGHT0, GL_AMBIENT, lightAmb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, lightDiff);
    glLightfv(GL_LIGHT0, GL_SPECULAR, lightSpec);

    // Lampu tambahan khusus interior lobby (posisi di plafon lobby) supaya
    // ruangan tetap terang wajar walau tertutup atap gedung dari lampu utama.
    GLfloat lobbyLightPos[] = {0.0f, 20.0f, 36.0f, 1.0f};
    GLfloat lobbyDiff[] = {0.55f, 0.55f, 0.5f, 1.0f};
    glLightfv(GL_LIGHT1, GL_POSITION, lobbyLightPos);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, lobbyDiff);

    glLightModelf(GL_LIGHT_MODEL_TWO_SIDE, 1.0f);
}

// =========================================================================
//  Callback GLUT
// =========================================================================
void display()
{
    glClearColor(0.55f, 0.75f, 0.92f, 1.0f); // langit biru cerah
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    if (camMode == CAM_FAR)
    {
        float yawRad = camYaw * 3.14159265f / 180.0f;
        float pitchRad = camPitch * 3.14159265f / 180.0f;

        float eyeX = camPosX + camDist * cosf(pitchRad) * sinf(yawRad);
        float eyeY = camHeight + camDist * sinf(pitchRad);
        float eyeZ = camPosZ + camDist * cosf(pitchRad) * cosf(yawRad);

        gluLookAt(eyeX, eyeY, eyeZ,
                  camPosX, 8.0f, camPosZ,
                  0.0f, 1.0f, 0.0f);
    }
    else
    {
        float yawRad = walkYaw * 3.14159265f / 180.0f;
        float pitchRad = walkPitch * 3.14159265f / 180.0f;

        float dirX = sinf(yawRad) * cosf(pitchRad);
        float dirY = sinf(pitchRad);
        float dirZ = -cosf(yawRad) * cosf(pitchRad);

        float eyeX = walkX;
        float eyeY = getHeight(walkX, walkZ) + WALK_EYE_HEIGHT;
        float eyeZ = walkZ;

        gluLookAt(eyeX, eyeY, eyeZ,
                  eyeX + dirX, eyeY + dirY, eyeZ + dirZ,
                  0.0f, 1.0f, 0.0f);
    }

    drawGround();
    drawRoads();
    drawVegetation();
    drawBuilding();
    drawHallScene(); // interior lobby, terlihat lewat lubang pintu / saat masuk

    glutSwapBuffers();
}

float smoothStep(float edge0, float edge1, float x)
{
    float t = clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

float clamp01(float v)
{
    if (v <= 0.0f)
        return 0.0f;
    if (v >= 1.0f)
        return 1.0f;
    return v;
}

float rectPad(float x, float z, float cx, float cz, float halfW, float halfD, float margin)
{
    float dx = fabsf(x - cx) - halfW;
    float dz = fabsf(z - cz) - halfD;
    float d = dx > dz ? dx : dz;
    return smoothStep(margin, 0.0f, d);
}

float getHeight(float x, float z)
{
    float distHill = sqrtf(x * x + (z - 10.0f) * (z - 10.0f));
    float plateauTop = 16.0f;
    float plateauRadius = 75.0f;
    float slopeRadius = 150.0f;
    float t = smoothStep(plateauRadius, slopeRadius, distHill);
    float h = plateauTop * (1.0f - t);

    if (x > 55.0f)
        h -= (x - 55.0f) * 0.12f;

    h += sinf(x * 0.045f) * cosf(z * 0.05f) * 1.2f + sinf(x * 0.1f + z * 0.08f) * 0.5f;

    float pad = fmaxf(
        rectPad(x, z, 13.0f, 36.0f, 75.0f, 28.0f, 10.0f),
        rectPad(x, z, 0.0f, 1.5f, 47.0f, 11.5f, 10.0f));
    h = h * (1.0f - pad) + plateauTop * pad;

    return h;
}

void getTerrainNormal(float x, float z, float &nx, float &ny, float &nz)
{
    float eps = 0.5f;
    float hL = getHeight(x - eps, z);
    float hR = getHeight(x + eps, z);
    float hD = getHeight(x, z - eps);
    float hU = getHeight(x, z + eps);
    nx = (hL - hR) / (2.0f * eps);
    nz = (hD - hU) / (2.0f * eps);
    ny = 1.0f;
    float len = sqrtf(nx * nx + ny * ny + nz * nz);
    nx /= len;
    ny /= len;
    nz /= len;
}

void reshape(int w, int h)
{
    if (h == 0)
        h = 1;
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(55.0, (double)w / (double)h, 0.5, 1000.0);
    glMatrixMode(GL_MODELVIEW);
}

// -------------------------------------------------------------------------
// Kolisi sederhana mode DEKAT (jalan kaki): pemain hanya bisa MASUK ke
// Gedung 1 lewat celah pintu di fasad depan (bukan menembus dinding
// padat), dan setelah berada di dalam lobby, gerakannya dibatasi oleh
// dinding kiri/kanan/belakang ruang lobby - persis seperti ruangan
// sungguhan.
// -------------------------------------------------------------------------
void resolveWalkCollision(float oldX, float oldZ, float &nx, float &nz)
{
    // 1) Fasad depan gedung: hanya bisa dilewati lewat celah pintu tengah
    bool crossesFacade = (oldZ - LOBBY_FRONT_Z) * (nz - LOBBY_FRONT_Z) < 0.0f;
    if (crossesFacade)
    {
        float t = (LOBBY_FRONT_Z - oldZ) / (nz - oldZ);
        float xAtWall = oldX + (nx - oldX) * t;
        if (fabs(xAtWall) > DOOR_HALF_W)
        {
            // Diblokir dinding padat - tahan di sisi asal
            nz = LOBBY_FRONT_Z + ((oldZ > LOBBY_FRONT_Z) ? 0.4f : -0.4f);
            nx = oldX;
        }
    }

    // 2) Di dalam rentang kedalaman lobby: batasi ke dinding kiri/kanan
    //    & dinding belakang ruangan
    if (nz < LOBBY_FRONT_Z + 0.5f && nz > LOBBY_BACK_Z - 3.0f)
    {
        if (nz < LOBBY_BACK_Z + 0.4f) nz = LOBBY_BACK_Z + 0.4f;
        if (nx < -LOBBY_HALF_W + 0.4f) nx = -LOBBY_HALF_W + 0.4f;
        if (nx >  LOBBY_HALF_W - 0.4f) nx =  LOBBY_HALF_W - 0.4f;
    }
}

void keyboard(unsigned char key, int, int)
{
    switch (key)
    {
    case 27: // ESC
        exit(0);
        break;
    case '1':
        camMode = CAM_FAR;
        break;
    case '2':
        camMode = CAM_NEAR;
        break;
    case 'w':
    case 'W':
        if (camMode == CAM_FAR)
        {
            camHeight += 3.0f;
        }
        else
        {
            float yawRad = walkYaw * 3.14159265f / 180.0f;
            float nx = walkX + sinf(yawRad) * WALK_MOVE_SPEED;
            float nz = walkZ + -cosf(yawRad) * WALK_MOVE_SPEED;
            resolveWalkCollision(walkX, walkZ, nx, nz);
            walkX = nx; walkZ = nz;
        }
        break;
    case 's':
    case 'S':
        if (camMode == CAM_FAR)
        {
            camHeight -= 3.0f;
            if (camHeight < 2.0f)
                camHeight = 2.0f;
        }
        else
        {
            float yawRad = walkYaw * 3.14159265f / 180.0f;
            float nx = walkX - sinf(yawRad) * WALK_MOVE_SPEED;
            float nz = walkZ - -cosf(yawRad) * WALK_MOVE_SPEED;
            resolveWalkCollision(walkX, walkZ, nx, nz);
            walkX = nx; walkZ = nz;
        }
        break;
    case 'a':
    case 'A':
        if (camMode == CAM_NEAR)
        {
            float yawRad = walkYaw * 3.14159265f / 180.0f;
            float nx = walkX - cosf(yawRad) * WALK_MOVE_SPEED;
            float nz = walkZ - sinf(yawRad) * WALK_MOVE_SPEED;
            resolveWalkCollision(walkX, walkZ, nx, nz);
            walkX = nx; walkZ = nz;
        }
        break;
    case 'd':
    case 'D':
        if (camMode == CAM_NEAR)
        {
            float yawRad = walkYaw * 3.14159265f / 180.0f;
            float nx = walkX + cosf(yawRad) * WALK_MOVE_SPEED;
            float nz = walkZ + sinf(yawRad) * WALK_MOVE_SPEED;
            resolveWalkCollision(walkX, walkZ, nx, nz);
            walkX = nx; walkZ = nz;
        }
        break;
    case 'r':
    case 'R':
        if (camMode == CAM_FAR)
        {
            camDist = 140.0f;
            camYaw = 35.0f;
            camPitch = 25.0f;
            camPosX = 0.0f;
            camPosZ = 60.0f;
            camHeight = 55.0f;
        }
        else
        {
            walkX = WALK_START_X;
            walkZ = WALK_START_Z;
            walkYaw = WALK_START_YAW;
            walkPitch = 0.0f;
        }
        break;
    }
    glutPostRedisplay();
}

void specialKeys(int key, int, int)
{
    if (camMode == CAM_FAR)
    {
        switch (key)
        {
        case GLUT_KEY_UP:
            camDist -= 4.0f;
            if (camDist < 10.0f)
                camDist = 10.0f;
            break;
        case GLUT_KEY_DOWN:
            camDist += 4.0f;
            break;
        case GLUT_KEY_LEFT:
            camYaw -= 4.0f;
            break;
        case GLUT_KEY_RIGHT:
            camYaw += 4.0f;
            break;
        }
    }
    else
    {
        switch (key)
        {
        case GLUT_KEY_LEFT:
            walkYaw -= WALK_TURN_SPEED;
            break;
        case GLUT_KEY_RIGHT:
            walkYaw += WALK_TURN_SPEED;
            break;
        case GLUT_KEY_UP:
            walkPitch += WALK_TURN_SPEED;
            if (walkPitch > 89.0f)
                walkPitch = 89.0f;
            break;
        case GLUT_KEY_DOWN:
            walkPitch -= WALK_TURN_SPEED;
            if (walkPitch < -89.0f)
                walkPitch = -89.0f;
            break;
        }
    }
    glutPostRedisplay();
}

void mouseButton(int button, int state, int x, int y)
{
    if (button == GLUT_LEFT_BUTTON)
    {
        mouseDragging = (state == GLUT_DOWN);
        lastMouseX = x;
        lastMouseY = y;
    }
}

void mouseMotion(int x, int y)
{
    if (mouseDragging)
    {
        int dx = x - lastMouseX;
        int dy = y - lastMouseY;
        if (camMode == CAM_FAR)
        {
            camYaw += dx * 0.3f;
            camPitch += dy * 0.3f;
            if (camPitch > 89.0f)
                camPitch = 89.0f;
            if (camPitch < 5.0f)
                camPitch = 5.0f;
        }
        else
        {
            walkYaw += dx * 0.3f;
            walkPitch -= dy * 0.3f;
            if (walkPitch > 89.0f)
                walkPitch = 89.0f;
            if (walkPitch < -89.0f)
                walkPitch = -89.0f;
        }
        lastMouseX = x;
        lastMouseY = y;
        glutPostRedisplay();
    }
}

// =========================================================================
//  Main
// =========================================================================
int main(int argc, char **argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH);
    glutInitWindowSize(1280, 800);
    glutCreateWindow("Campus 3D + Lobby FTI - Tekan 1: Mode Jauh / 2: Mode Dekat (jalan masuk lewat pintu)");

    setupLighting();
    generateVegetation();

    // Tinggi lantai interior lobby disamakan dengan tinggi tanah gedung
    // (dataran yang sudah diratakan oleh rectPad() di getHeight()),
    // supaya lantai lobby menyatu mulus dengan tanah luar di ambang pintu.
    lobbyFloorY = getHeight(0.0f, 36.0f);

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutSpecialFunc(specialKeys);
    glutMouseFunc(mouseButton);
    glutMotionFunc(mouseMotion);

    glutMainLoop();
    return 0;
}
