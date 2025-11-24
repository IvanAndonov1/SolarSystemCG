#include <iostream>
#include <vector>
#include <cmath>
#include <string>
#include <cstdlib>
#include <ctime>
#include <algorithm>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

// ============================================================
// Global state / settings
// ============================================================

float gAspect = 1280.0f / 720.0f;
float gZoom   = 1.0f;

float gOrbitSpeedFactor    = 1.0f;
float gAsteroidSpeedFactor = 1.0f;

int gDestroyedCount = 0;

// Orbit camera state
float  gCamAzimuthDeg   = 90.0f;
float  gCamElevationDeg = 22.0f;
bool   gPrevMouseRight  = false;
double gPrevMouseX      = 0.0;
double gPrevMouseY      = 0.0;

// Input / sim state
std::vector<struct Asteroid> gAsteroids;
bool  gSpawnKeyPrev        = false;
float gLastTime            = 0.0f;
int   gSelectedPlanetIndex = 0;
bool  gPrevMouseLeft       = false;

// Helpers
inline float clampf(float x, float lo, float hi)
{
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

inline float randf(float lo, float hi)
{
    return lo + (hi - lo) * (float(rand()) / float(RAND_MAX));
}

// ============================================================
// Shader helper
// ============================================================

struct Shader
{
    unsigned int id;

    Shader(const char* vertexSrc, const char* fragmentSrc)
    {
        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &vertexSrc, nullptr);
        glCompileShader(vs);
        checkCompileErrors(vs, "VERTEX");

        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &fragmentSrc, nullptr);
        glCompileShader(fs);
        checkCompileErrors(fs, "FRAGMENT");

        id = glCreateProgram();
        glAttachShader(id, vs);
        glAttachShader(id, fs);
        glLinkProgram(id);
        checkCompileErrors(id, "PROGRAM");

        glDeleteShader(vs);
        glDeleteShader(fs);
    }

    void use() const { glUseProgram(id); }

    void setFloat(const char* name, float v) const
    {
        int loc = glGetUniformLocation(id, name);
        if (loc != -1) glUniform1f(loc, v);
    }

    void setInt(const char* name, int v) const
    {
        int loc = glGetUniformLocation(id, name);
        if (loc != -1) glUniform1i(loc, v);
    }

    void setVec2(const char* name, float x, float y) const
    {
        int loc = glGetUniformLocation(id, name);
        if (loc != -1) glUniform2f(loc, x, y);
    }

    void setVec3(const char* name, float x, float y, float z) const
    {
        int loc = glGetUniformLocation(id, name);
        if (loc != -1) glUniform3f(loc, x, y, z);
    }

    void setVec3(const char* name, const glm::vec3& v) const
    {
        setVec3(name, v.x, v.y, v.z);
    }

    void setMat4(const char* name, const glm::mat4& m) const
    {
        int loc = glGetUniformLocation(id, name);
        if (loc != -1)
            glUniformMatrix4fv(loc, 1, GL_FALSE, glm::value_ptr(m));
    }

private:
    static void checkCompileErrors(unsigned int shader, const char* type)
    {
        int  success;
        char infoLog[1024];

        if (std::string(type) == "PROGRAM")
        {
            glGetProgramiv(shader, GL_LINK_STATUS, &success);
            if (!success)
            {
                glGetProgramInfoLog(shader, 1024, nullptr, infoLog);
                std::cerr << "ERROR::SHADER::PROGRAM::LINKING_FAILED\n"
                          << infoLog << std::endl;
            }
        }
        else
        {
            glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
            if (!success)
            {
                glGetShaderInfoLog(shader, 1024, nullptr, infoLog);
                std::cerr << "ERROR::SHADER::" << type << "::COMPILATION_FAILED\n"
                          << infoLog << std::endl;
            }
        }
    }
};

// ============================================================
// Texture helper
// ============================================================

struct Texture
{
    unsigned int id = 0;
    int width = 0, height = 0, channels = 0;
};

Texture loadTexture(const char* path)
{
    Texture tex;
    stbi_set_flip_vertically_on_load(true);

    unsigned char* data = stbi_load(path, &tex.width, &tex.height, &tex.channels, 0);
    if (!data)
    {
        std::cerr << "Failed to load texture: " << path << std::endl;
        return tex;
    }

    glGenTextures(1, &tex.id);
    glBindTexture(GL_TEXTURE_2D, tex.id);

    GLenum format = GL_RGB;
    if (tex.channels == 1)      format = GL_RED;
    else if (tex.channels == 3) format = GL_RGB;
    else if (tex.channels == 4) format = GL_RGBA;

    glTexImage2D(GL_TEXTURE_2D, 0, format, tex.width, tex.height, 0, format,
                 GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    stbi_image_free(data);
    return tex;
}

// ============================================================
// Sphere mesh
// ============================================================

struct SphereMesh
{
    unsigned int vao = 0, vbo = 0, ebo = 0;
    GLsizei indexCount = 0;
};

SphereMesh createSphere(unsigned int sectorCount, unsigned int stackCount)
{
    SphereMesh mesh;

    constexpr float PI = 3.14159265359f;
    const float radius = 0.5f;

    std::vector<float> vertices;
    std::vector<unsigned int> indices;

    const float sectorStep = 2.0f * PI / static_cast<float>(sectorCount);
    const float stackStep  = PI / static_cast<float>(stackCount);

    for (unsigned int i = 0; i <= stackCount; ++i)
    {
        float stackAngle = PI / 2.0f - i * stackStep;
        float xy = radius * cosf(stackAngle);
        float z  = radius * sinf(stackAngle);
        float v  = static_cast<float>(i) / static_cast<float>(stackCount);

        for (unsigned int j = 0; j <= sectorCount; ++j)
        {
            float sectorAngle = j * sectorStep;
            float x = xy * cosf(sectorAngle);
            float y = xy * sinf(sectorAngle);
            float u = static_cast<float>(j) / static_cast<float>(sectorCount);

            vertices.push_back(x); vertices.push_back(y); vertices.push_back(z);
            vertices.push_back(x / radius); vertices.push_back(y / radius); vertices.push_back(z / radius);
            vertices.push_back(u); vertices.push_back(v);
        }
    }

    for (unsigned int i = 0; i < stackCount; ++i)
    {
        unsigned int k1 = i * (sectorCount + 1);
        unsigned int k2 = k1 + sectorCount + 1;

        for (unsigned int j = 0; j < sectorCount; ++j, ++k1, ++k2)
        {
            if (i != 0)
            {
                indices.push_back(k1);
                indices.push_back(k2);
                indices.push_back(k1 + 1);
            }

            if (i != stackCount - 1)
            {
                indices.push_back(k1 + 1);
                indices.push_back(k2);
                indices.push_back(k2 + 1);
            }
        }
    }

    mesh.indexCount = static_cast<GLsizei>(indices.size());

    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);
    glGenBuffers(1, &mesh.ebo);

    glBindVertexArray(mesh.vao);

    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float),
                 vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int),
                 indices.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float),
                          (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float),
                          (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);

    glBindVertexArray(0);
    return mesh;
}

// ============================================================
// Orbit mesh
// ============================================================

struct OrbitMesh
{
    unsigned int vao = 0, vbo = 0;
    GLsizei vertexCount = 0;
};

OrbitMesh createOrbitCircle(unsigned int segments)
{
    OrbitMesh mesh;
    std::vector<float> vertices;
    vertices.reserve(segments * 3);

    constexpr float PI = 3.14159265359f;
    for (unsigned int i = 0; i < segments; ++i)
    {
        float angle = 2.0f * PI * static_cast<float>(i) / static_cast<float>(segments);
        vertices.push_back(std::cos(angle));
        vertices.push_back(0.0f);
        vertices.push_back(std::sin(angle));
    }

    mesh.vertexCount = static_cast<GLsizei>(segments);

    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);

    glBindVertexArray(mesh.vao);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float),
                 vertices.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glBindVertexArray(0);
    return mesh;
}

// ============================================================
// UI quad
// ============================================================

struct UIQuad
{
    unsigned int vao = 0, vbo = 0;
};

UIQuad createUIQuad()
{
    UIQuad q;
    glGenVertexArrays(1, &q.vao);
    glGenBuffers(1, &q.vbo);

    glBindVertexArray(q.vao);
    glBindBuffer(GL_ARRAY_BUFFER, q.vbo);
    glBufferData(GL_ARRAY_BUFFER, 12 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);

    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glBindVertexArray(0);
    return q;
}

void drawUIQuad(const UIQuad& q, const Shader& uiShader,
                float x, float y, float w, float h,
                int screenW, int screenH,
                float r, float g, float b, float a)
{
    uiShader.use();
    uiShader.setVec2("uScreenSize", static_cast<float>(screenW), static_cast<float>(screenH));
    uiShader.setVec3("uColor", r, g, b);
    uiShader.setFloat("uAlpha", a);

    float verts[12] =
    {
        x,     y,
        x + w, y,
        x + w, y + h,

        x,     y,
        x + w, y + h,
        x,     y + h
    };

    glBindVertexArray(q.vao);
    glBindBuffer(GL_ARRAY_BUFFER, q.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

// ============================================================
// Background quad
// ============================================================

struct BackgroundQuad
{
    unsigned int vao = 0, vbo = 0, ebo = 0;
};

BackgroundQuad createBackgroundQuad()
{
    BackgroundQuad q;

    float verts[] = {
        -1.f, -1.f,  0.f, 0.f,
         1.f, -1.f,  1.f, 0.f,
         1.f,  1.f,  1.f, 1.f,
        -1.f,  1.f,  0.f, 1.f
    };

    unsigned int inds[] = { 0, 1, 2, 0, 2, 3 };

    glGenVertexArrays(1, &q.vao);
    glGenBuffers(1, &q.vbo);
    glGenBuffers(1, &q.ebo);

    glBindVertexArray(q.vao);

    glBindBuffer(GL_ARRAY_BUFFER, q.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, q.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(inds), inds, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);
    return q;
}

// ============================================================
// Planet / Asteroid data
// ============================================================

struct Planet
{
    std::string name;

    float orbitRadius   = 0.0f;
    float orbitSpeed    = 0.0f;
    float scale         = 1.0f;

    glm::vec3 color     = glm::vec3(1.0f);

    float selfRotationSpeed = 0.0f;
    float inclinationDeg    = 0.0f;
    bool  alive             = true;

    bool  hasRing     = false;
    float ringInner   = 0.0f;
    float ringOuter   = 0.0f;
    float ringTiltDeg = 0.0f;

    bool  hasMoon           = false;
    float moonOrbitRadius   = 0.0f;
    float moonOrbitSpeed    = 0.0f;
    float moonScale         = 0.0f;

    float orbitEccentricity = 0.0f;
    float moonOrbitMultiplier = 0.0f;
};

struct Asteroid
{
    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 velocity = glm::vec3(0.0f);
    float scale        = 0.2f;
    bool  active       = true;

    int   targetIndex  = -1;
    float speed        = 3.0f;
};

// ============================================================
// Particle system
// ============================================================

struct Particle
{
    glm::vec3 pos   = glm::vec3(0.0f);
    glm::vec3 vel   = glm::vec3(0.0f);
    glm::vec3 color = glm::vec3(1.0f);

    float life    = 0.0f;
    float maxLife = 1.0f;
    float size    = 3.0f;

    bool active = true;
};

std::vector<Particle> gParticles;

struct ParticleMesh
{
    unsigned int vao = 0;
    unsigned int vbo = 0;
};

ParticleMesh createParticleMesh()
{
    ParticleMesh pm;
    glGenVertexArrays(1, &pm.vao);
    glGenBuffers(1, &pm.vbo);

    glBindVertexArray(pm.vao);
    glBindBuffer(GL_ARRAY_BUFFER, pm.vbo);
    glBufferData(GL_ARRAY_BUFFER, 1, nullptr, GL_DYNAMIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float),
                          (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float),
                          (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);

    glBindVertexArray(0);
    return pm;
}

void spawnDisintegrationParticles(const Planet& p, const glm::vec3& planetPos)
{
    const int count = 260;
    float baseSpeed = 1.4f + p.scale * 9.0f;
    float radius    = 0.5f * p.scale;

    for (int i = 0; i < count; ++i)
    {
        float theta = randf(0.0f, 2.0f * 3.1415926f);
        float phi   = acosf(randf(-1.0f, 1.0f));

        glm::vec3 dir(
            sinf(phi) * cosf(theta),
            cosf(phi),
            sinf(phi) * sinf(theta)
        );
        dir = glm::normalize(dir);

        glm::vec3 tangent = glm::cross(dir, glm::vec3(0, 1, 0));
        if (glm::length(tangent) < 0.001f)
            tangent = glm::cross(dir, glm::vec3(1, 0, 0));
        tangent = glm::normalize(tangent);

        Particle pt;
        pt.pos  = planetPos + dir * randf(0.0f, radius);
        pt.vel  = dir * randf(baseSpeed * 0.9f, baseSpeed * 2.2f);
        pt.vel += tangent * randf(-baseSpeed * 0.8f, baseSpeed * 0.8f);

        pt.color   = p.color * randf(0.8f, 1.25f);
        pt.maxLife = randf(3.5f, 6.0f);
        pt.life    = pt.maxLife;
        pt.size    = randf(2.5f, 7.0f);
        pt.active  = true;

        gParticles.push_back(pt);
    }
}

void updateParticles(float dt)
{
    for (auto& pt : gParticles)
    {
        if (!pt.active) continue;

        pt.pos += pt.vel * dt;
        pt.vel *= 0.995f;

        pt.life -= dt;
        if (pt.life <= 0.0f)
            pt.active = false;
    }
}

// ============================================================
// Shockwave system
// ============================================================

struct Shockwave
{
    glm::vec3 pos = glm::vec3(0.0f);

    float radius    = 0.0f;
    float maxRadius = 1.0f;

    float life    = 1.0f;
    float maxLife = 1.0f;

    float inclinationDeg = 0.0f;
    bool active = true;
};

std::vector<Shockwave> gShockwaves;

void spawnShockwave(const Planet& p, const glm::vec3& pos)
{
    Shockwave s;
    s.pos = pos;

    s.radius    = p.scale * 0.7f;
    s.maxRadius = p.scale * 12.0f + 1.5f;

    s.maxLife = 1.8f;
    s.life    = s.maxLife;

    s.inclinationDeg = p.inclinationDeg;
    s.active = true;

    gShockwaves.push_back(s);
}

void updateShockwaves(float dt)
{
    for (auto& s : gShockwaves)
    {
        if (!s.active) continue;

        s.radius = s.radius + (s.maxRadius - s.radius) * (dt / s.maxLife * 1.4f);

        s.life -= dt;
        if (s.life <= 0.0f)
            s.active = false;
    }
}

// ============================================================
// Orbit / position helpers
// ============================================================

inline float getOrbitAngle(const Planet& p, float timeSec)
{
    return timeSec * p.orbitSpeed * gOrbitSpeedFactor;
}

glm::vec3 getPlanetPos(const Planet& p, float timeSec)
{
    float a = p.orbitRadius;
    float e = clampf(p.orbitEccentricity, 0.0f, 0.95f);
    float b = a * std::sqrt(1.0f - e * e);

    float ang = getOrbitAngle(p, timeSec);

    glm::vec3 pos(
        a * (std::cos(ang) - e),
        0.0f,
        b * std::sin(ang)
    );

    float incRad = glm::radians(p.inclinationDeg);
    glm::mat4 tilt = glm::rotate(glm::mat4(1.0f), incRad, glm::vec3(1, 0, 0));
    pos = glm::vec3(tilt * glm::vec4(pos, 1.0f));

    return pos;
}

// ============================================================
// Callbacks
// ============================================================

void framebuffer_size_callback(GLFWwindow*, int w, int h)
{
    glViewport(0, 0, w, h);
    if (h != 0)
        gAspect = static_cast<float>(w) / static_cast<float>(h);
}

void scroll_callback(GLFWwindow*, double, double yoffset)
{
    constexpr float zoomSpeed = 0.1f;
    gZoom *= (1.0f - zoomSpeed * static_cast<float>(yoffset));
    gZoom = clampf(gZoom, 0.5f, 4.0f);
}

// ============================================================
// MAIN
// ============================================================

int main()
{
    srand(static_cast<unsigned int>(time(nullptr)));

    if (!glfwInit())
    {
        std::cerr << "Failed to initialize GLFW\n";
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

#ifdef _WIN32
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    GLFWwindow* window = glfwCreateWindow(1280, 720, "Orbital Collision Simulator",
                                          nullptr, nullptr);
    if (!window)
    {
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetScrollCallback(window, scroll_callback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cerr << "Failed to initialize GLAD\n";
        glfwTerminate();
        return -1;
    }

    glEnable(GL_DEPTH_TEST);

    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    framebuffer_size_callback(window, width, height);

    gLastTime = static_cast<float>(glfwGetTime());

    // ---------------- Shaders ----------------

    const char* planetVertexSrc = R"(
        #version 330 core
        layout (location = 0) in vec3 aPos;
        layout (location = 1) in vec3 aNormal;
        layout (location = 2) in vec2 aTexCoord;

        uniform mat4 uMVP;
        uniform mat4 uModel;

        out vec3 FragPos;
        out vec3 Normal;
        out vec2 TexCoord;

        void main()
        {
            vec4 worldPos = uModel * vec4(aPos, 1.0);
            FragPos = worldPos.xyz;
            Normal = mat3(transpose(inverse(uModel))) * aNormal;
            TexCoord = aTexCoord;
            gl_Position = uMVP * vec4(aPos, 1.0);
        }
    )";

    const char* planetFragmentSrc = R"(
        #version 330 core
        out vec4 FragColor;

        in vec3 FragPos;
        in vec3 Normal;
        in vec2 TexCoord;

        uniform vec3 uColor;
        uniform sampler2D uTexture;
        uniform bool uUseTexture;

        uniform vec3 uViewPos;
        uniform vec3 uLightPos;
        uniform vec3 uLightColor;

        uniform float uAmbientStrength;
        uniform float uSpecularStrength;
        uniform float uShininess;

        void main()
        {
            vec3 norm = normalize(Normal);

            vec3 ambient = uAmbientStrength * uLightColor;

            vec3 lightDir = normalize(uLightPos - FragPos);
            float diff = max(dot(norm, lightDir), 0.0);
            vec3 diffuse = diff * uLightColor;

            vec3 viewDir = normalize(uViewPos - FragPos);
            vec3 halfwayDir = normalize(lightDir + viewDir);
            float spec = pow(max(dot(norm, halfwayDir), 0.0), uShininess);
            vec3 specular = uSpecularStrength * spec * uLightColor;

            vec3 baseColor = uUseTexture ? texture(uTexture, TexCoord).rgb : uColor;
            vec3 lighting = (ambient + diffuse + specular) * baseColor;

            float gamma = 2.2;
            vec3 gammaCorrected = pow(lighting, vec3(1.0 / gamma));
            FragColor = vec4(gammaCorrected, 1.0);
        }
    )";

    Shader planetShader(planetVertexSrc, planetFragmentSrc);

    const char* orbitVertexSrc = R"(
        #version 330 core
        layout (location = 0) in vec3 aPos;

        uniform mat4 uMVP;
        uniform float uRadiusX;
        uniform float uRadiusZ;
        uniform float uEccentricity;
        uniform float uInclinationDeg;

        void main()
        {
            vec3 pos = vec3(aPos.x * uRadiusX, 0.0, aPos.z * uRadiusZ);
            pos.x -= uRadiusX * uEccentricity;

            float inc = radians(uInclinationDeg);
            mat3 tilt = mat3(
                1, 0, 0,
                0, cos(inc), -sin(inc),
                0, sin(inc),  cos(inc)
            );
            pos = tilt * pos;

            gl_Position = uMVP * vec4(pos, 1.0);
        }
    )";

    const char* orbitFragmentSrc = R"(
        #version 330 core
        out vec4 FragColor;
        uniform vec3 uColor;
        void main(){ FragColor = vec4(uColor, 1.0); }
    )";

    Shader orbitShader(orbitVertexSrc, orbitFragmentSrc);

    const char* uiVertexSrc = R"(
        #version 330 core
        layout (location = 0) in vec2 aPos;
        uniform vec2 uScreenSize;
        void main()
        {
            vec2 ndc = aPos / uScreenSize * 2.0 - 1.0;
            ndc.y = -ndc.y;
            gl_Position = vec4(ndc, 0.0, 1.0);
        }
    )";

    const char* uiFragmentSrc = R"(
        #version 330 core
        out vec4 FragColor;
        uniform vec3 uColor;
        uniform float uAlpha;
        void main(){ FragColor = vec4(uColor, uAlpha); }
    )";

    Shader uiShader(uiVertexSrc, uiFragmentSrc);

    const char* bgVertexSrc = R"(
        #version 330 core
        layout (location = 0) in vec2 aPos;
        layout (location = 1) in vec2 aUV;
        out vec2 TexCoord;
        void main()
        {
            TexCoord = aUV;
            gl_Position = vec4(aPos, 0.0, 1.0);
        }
    )";

    const char* bgFragmentSrc = R"(
        #version 330 core
        out vec4 FragColor;
        in vec2 TexCoord;
        uniform sampler2D uBackground;
        void main(){ FragColor = texture(uBackground, TexCoord); }
    )";

    Shader bgShader(bgVertexSrc, bgFragmentSrc);

    const char* particleVertexSrc = R"(
        #version 330 core
        layout(location=0) in vec3 aPos;
        layout(location=1) in vec3 aColor;
        layout(location=2) in float aLife;

        uniform mat4 uVP;

        out vec3 vColor;
        out float vLife;

        void main()
        {
            vColor = aColor;
            vLife  = aLife;
            gl_Position = uVP * vec4(aPos, 1.0);
            gl_PointSize = mix(6.0, 1.5, 1.0 - vLife);
        }
    )";

    const char* particleFragmentSrc = R"(
        #version 330 core
        in vec3 vColor;
        in float vLife;
        out vec4 FragColor;

        void main()
        {
            float alpha = vLife;
            vec3 color = vColor * (0.6 + 0.6 * vLife);
            FragColor = vec4(color, alpha);
        }
    )";

    Shader particleShader(particleVertexSrc, particleFragmentSrc);

    planetShader.use();
    planetShader.setInt("uTexture", 0);

    bgShader.use();
    bgShader.setInt("uBackground", 0);

    // ---------------- Meshes ----------------

    SphereMesh     sphere        = createSphere(40, 20);
    OrbitMesh      orbit         = createOrbitCircle(256);
    UIQuad         uiQuad        = createUIQuad();
    BackgroundQuad bgQuad        = createBackgroundQuad();
    ParticleMesh   particlesMesh = createParticleMesh();

    // ---------------- Scene data ----------------

    float sunScale             = 1.0f;
    float sunSelfRotationSpeed = 0.4f;

    std::vector<Planet> planets =
    {
        { "Mercury", 1.2f, 2.2f, 0.12f, glm::vec3(0.75f), 4.0f, 7.0f,
          true, false, 0,0,0, false, 0,0,0, 0.205f, 0.0f },

        { "Venus",   1.7f, 1.7f, 0.18f, glm::vec3(0.95f,0.7f,0.3f), 3.2f, 3.4f,
          true, false, 0,0,0, false, 0,0,0, 0.007f, 0.0f },

        { "Earth",   2.2f, 1.3f, 0.20f, glm::vec3(0.3f,0.6f,1.0f), 5.0f, 0.0f,
          true, false, 0,0,0, true, 0.45f, 0.0f, 0.06f, 0.017f, 13.0f },

        { "Mars",    2.8f, 1.1f, 0.16f, glm::vec3(0.95f,0.3f,0.2f), 4.5f, 1.85f,
          true, false, 0,0,0, false, 0,0,0, 0.093f, 0.0f }
    };

    Texture texSun        = loadTexture("sun.jpg");
    Texture texP1         = loadTexture("planet1.jpg");
    Texture texP2         = loadTexture("planet2.jpg");
    Texture texP3         = loadTexture("planet3.jpg");
    Texture texP4         = loadTexture("planet4.jpg");
    Texture texAsteroid   = loadTexture("asteroid.jpg");
    Texture texBackground = loadTexture("space.jpg");

    std::vector<Texture> planetTextures = { texP1, texP2, texP3, texP4 };

    constexpr float orbitMin    = 0.2f, orbitMax    = 3.0f;
    constexpr float asteroidMin = 0.2f, asteroidMax = 3.0f;

    // ========================================================
    // Main loop
    // ========================================================

    while (!glfwWindowShouldClose(window))
    {
        float currentTime = static_cast<float>(glfwGetTime());
        float dt = currentTime - gLastTime;
        if (dt > 0.1f) dt = 0.1f;
        gLastTime = currentTime;

        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);

        glfwGetFramebufferSize(window, &width, &height);
        if (height != 0)
            gAspect = static_cast<float>(width) / static_cast<float>(height);

        double mouseX, mouseY;
        glfwGetCursorPos(window, &mouseX, &mouseY);
        int mouseLeft  = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT);
        int mouseRight = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT);

        if (mouseRight == GLFW_PRESS)
        {
            if (!gPrevMouseRight)
            {
                gPrevMouseX = mouseX;
                gPrevMouseY = mouseY;
            }

            double dx = mouseX - gPrevMouseX;
            double dy = mouseY - gPrevMouseY;

            gPrevMouseX = mouseX;
            gPrevMouseY = mouseY;

            constexpr float sens = 0.15f;
            gCamAzimuthDeg   += static_cast<float>(dx) * sens;
            gCamElevationDeg += static_cast<float>(-dy) * sens;

            gCamElevationDeg = clampf(gCamElevationDeg, -85.0f, 85.0f);
        }
        gPrevMouseRight = (mouseRight == GLFW_PRESS);

        float panelWidth = 220.0f;
        float panelX     = static_cast<float>(width) - panelWidth;

        float buttonHeight = 40.0f;
        float buttonMargin = 10.0f;
        float buttonX      = panelX + 10.0f;
        float buttonYStart = 20.0f;
        float buttonW      = panelWidth - 20.0f;

        float sliderW = panelWidth - 20.0f;
        float sliderH = 20.0f;
        float sliderX = panelX + 10.0f;

        float slidersStartY =
            buttonYStart + static_cast<float>(planets.size()) * (buttonHeight + buttonMargin) + 30.0f;

        bool mouseJustPressed = (mouseLeft == GLFW_PRESS && !gPrevMouseLeft);

        if (mouseJustPressed)
        {
            for (size_t i = 0; i < planets.size(); ++i)
            {
                float by = buttonYStart + static_cast<float>(i) * (buttonHeight + buttonMargin);
                if (mouseX >= buttonX && mouseX <= buttonX + buttonW &&
                    mouseY >= by && mouseY <= by + buttonHeight)
                {
                    gSelectedPlanetIndex = static_cast<int>(i);
                }
            }
        }

        if (mouseLeft == GLFW_PRESS)
        {
            float orbitSliderY = slidersStartY;
            if (mouseX >= sliderX && mouseX <= sliderX + sliderW &&
                mouseY >= orbitSliderY && mouseY <= orbitSliderY + sliderH)
            {
                float t = static_cast<float>(mouseX - sliderX) / sliderW;
                t = clampf(t, 0.0f, 1.0f);
                gOrbitSpeedFactor = orbitMin + t * (orbitMax - orbitMin);
            }

            float asteroidSliderY = slidersStartY + sliderH + 20.0f;
            if (mouseX >= sliderX && mouseX <= sliderX + sliderW &&
                mouseY >= asteroidSliderY && mouseY <= asteroidSliderY + sliderH)
            {
                float t = static_cast<float>(mouseX - sliderX) / sliderW;
                t = clampf(t, 0.0f, 1.0f);
                gAsteroidSpeedFactor = asteroidMin + t * (asteroidMax - asteroidMin);
            }
        }

        gPrevMouseLeft = (mouseLeft == GLFW_PRESS);

        glm::mat4 projection = glm::perspective(glm::radians(45.0f), gAspect, 0.1f, 100.0f);

        float baseDist = 8.0f;
        float radius   = baseDist * gZoom;

        float az = glm::radians(gCamAzimuthDeg);
        float el = glm::radians(gCamElevationDeg);

        glm::vec3 camPos(
            radius * cosf(el) * cosf(az),
            radius * sinf(el),
            radius * cosf(el) * sinf(az)
        );

        glm::mat4 view = glm::lookAt(camPos, glm::vec3(0.0f),
                                     glm::vec3(0.0f, 1.0f, 0.0f));

        planetShader.use();
        planetShader.setVec3("uViewPos", camPos);
        planetShader.setVec3("uLightPos", 0.0f, 0.0f, 0.0f);
        planetShader.setVec3("uLightColor", 1.0f, 0.97f, 0.9f);
        planetShader.setFloat("uAmbientStrength", 0.25f);
        planetShader.setFloat("uSpecularStrength", 0.6f);
        planetShader.setFloat("uShininess", 32.0f);

        int spawnState = glfwGetKey(window, GLFW_KEY_F);
        if (spawnState == GLFW_PRESS && !gSpawnKeyPrev)
        {
            if (planets[gSelectedPlanetIndex].alive)
            {
                Asteroid a;
                a.position    = camPos;
                a.targetIndex = gSelectedPlanetIndex;
                a.speed       = 3.0f * gAsteroidSpeedFactor;
                a.scale       = 0.2f;
                a.active      = true;
                gAsteroids.push_back(a);
            }
        }
        gSpawnKeyPrev = (spawnState == GLFW_PRESS);

        for (auto& a : gAsteroids)
        {
            if (!a.active) continue;

            if (a.targetIndex >= 0 && planets[a.targetIndex].alive)
            {
                glm::vec3 targetPos = getPlanetPos(planets[a.targetIndex], currentTime);
                glm::vec3 dir = glm::normalize(targetPos - a.position);
                a.velocity = dir * a.speed;
            }

            a.position += a.velocity * dt;

            if (glm::length(a.position) > 50.0f)
                a.active = false;
        }

        for (auto& a : gAsteroids)
        {
            if (!a.active) continue;

            for (auto& p : planets)
            {
                if (!p.alive) continue;

                glm::vec3 planetPos = getPlanetPos(p, currentTime);

                float planetRadius   = 0.5f * p.scale * 1.2f;
                float asteroidRadius = 0.5f * a.scale;
                float sumR = planetRadius + asteroidRadius;

                glm::vec3 diff = a.position - planetPos;
                float dist2 = glm::dot(diff, diff);

                if (dist2 <= sumR * sumR)
                {
                    p.alive  = false;
                    a.active = false;
                    gDestroyedCount++;

                    spawnDisintegrationParticles(p, planetPos);
                    spawnShockwave(p, planetPos);
                    break;
                }
            }
        }

        updateParticles(dt);
        updateShockwaves(dt);

        // ---------------- Render ----------------

        glClearColor(0.0f, 0.0f, 0.02f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // Background
        glDisable(GL_DEPTH_TEST);
        bgShader.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texBackground.id);
        glBindVertexArray(bgQuad.vao);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);

        // Orbits
        orbitShader.use();
        orbitShader.setMat4("uMVP", projection * view);

        glBindVertexArray(orbit.vao);
        for (size_t i = 0; i < planets.size(); ++i)
        {
            const Planet& p = planets[i];

            float aAxis = p.orbitRadius;
            float e     = clampf(p.orbitEccentricity, 0.0f, 0.95f);
            float bAxis = aAxis * std::sqrt(1.0f - e * e);

            orbitShader.setFloat("uRadiusX", aAxis);
            orbitShader.setFloat("uRadiusZ", bAxis);
            orbitShader.setFloat("uEccentricity", e);
            orbitShader.setFloat("uInclinationDeg", p.inclinationDeg);

            orbitShader.setVec3("uColor",
                (i == static_cast<size_t>(gSelectedPlanetIndex) && p.alive)
                    ? glm::vec3(0.9f, 0.9f, 0.3f)
                    : glm::vec3(0.4f, 0.4f, 0.4f)
            );

            glDrawArrays(GL_LINE_LOOP, 0, orbit.vertexCount);
        }
        glBindVertexArray(0);

        // Shockwaves
        {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            glLineWidth(3.5f);

            orbitShader.use();
            glBindVertexArray(orbit.vao);

            for (const auto& s : gShockwaves)
            {
                if (!s.active) continue;

                float lifeNorm = clampf(s.life / s.maxLife, 0.0f, 1.0f);

                orbitShader.setFloat("uRadiusX", s.radius);
                orbitShader.setFloat("uRadiusZ", s.radius);
                orbitShader.setFloat("uEccentricity", 0.0f);
                orbitShader.setFloat("uInclinationDeg", s.inclinationDeg);

                glm::vec3 col = glm::vec3(1.0f, 0.9f, 0.4f) * lifeNorm;
                orbitShader.setVec3("uColor", col);

                glm::mat4 swMVP =
                    projection * view * glm::translate(glm::mat4(1.0f), s.pos);
                orbitShader.setMat4("uMVP", swMVP);

                glDrawArrays(GL_LINE_LOOP, 0, orbit.vertexCount);
            }

            glBindVertexArray(0);

            orbitShader.use();
            orbitShader.setMat4("uMVP", projection * view);

            glLineWidth(1.0f);
            glDisable(GL_BLEND);
        }

        // Sun + planets + moon + asteroids
        planetShader.use();
        glBindVertexArray(sphere.vao);
        glActiveTexture(GL_TEXTURE0);

        // Sun
        {
            glm::mat4 model(1.0f);
            model = glm::rotate(model, currentTime * sunSelfRotationSpeed, glm::vec3(0, 1, 0));
            model = glm::scale(model, glm::vec3(sunScale));

            planetShader.setMat4("uModel", model);
            planetShader.setMat4("uMVP", projection * view * model);

            planetShader.setInt("uUseTexture", texSun.id ? 1 : 0);
            planetShader.setVec3("uColor", glm::vec3(1.0f, 0.9f, 0.3f));
            glBindTexture(GL_TEXTURE_2D, texSun.id);

            glDrawElements(GL_TRIANGLES, sphere.indexCount, GL_UNSIGNED_INT, 0);
        }

        // Planets + moon
        for (size_t i = 0; i < planets.size(); ++i)
        {
            Planet& p = planets[i];
            if (!p.alive) continue;

            float orbitAngle = getOrbitAngle(p, currentTime);
            glm::vec3 pos = getPlanetPos(p, currentTime);

            glm::mat4 model(1.0f);
            model = glm::translate(model, pos);
            model = glm::rotate(model, currentTime * p.selfRotationSpeed, glm::vec3(0, 1, 0));
            model = glm::scale(model, glm::vec3(p.scale));

            planetShader.setMat4("uModel", model);
            planetShader.setMat4("uMVP", projection * view * model);

            bool useTex = (i < planetTextures.size() && planetTextures[i].id != 0);
            planetShader.setInt("uUseTexture", useTex ? 1 : 0);

            glm::vec3 drawColor =
                p.color * ((static_cast<int>(i) == gSelectedPlanetIndex) ? 1.2f : 1.0f);
            planetShader.setVec3("uColor", drawColor);

            glBindTexture(GL_TEXTURE_2D, useTex ? planetTextures[i].id : 0);
            glDrawElements(GL_TRIANGLES, sphere.indexCount, GL_UNSIGNED_INT, 0);

            if (p.hasMoon)
            {
                float moonAngle = orbitAngle * p.moonOrbitMultiplier;

                glm::vec3 moonOffset(
                    p.moonOrbitRadius * std::cos(moonAngle),
                    0.0f,
                    p.moonOrbitRadius * std::sin(moonAngle)
                );

                float incRad = glm::radians(p.inclinationDeg);
                glm::mat4 tilt = glm::rotate(glm::mat4(1.0f), incRad, glm::vec3(1, 0, 0));
                moonOffset = glm::vec3(tilt * glm::vec4(moonOffset, 1.0f));

                glm::vec3 moonPos = pos + moonOffset;

                glm::mat4 moonModel(1.0f);
                moonModel = glm::translate(moonModel, moonPos);
                moonModel = glm::scale(moonModel, glm::vec3(p.moonScale));

                planetShader.setMat4("uModel", moonModel);
                planetShader.setMat4("uMVP", projection * view * moonModel);

                planetShader.setInt("uUseTexture", texAsteroid.id ? 1 : 0);
                planetShader.setVec3("uColor", glm::vec3(0.7f));
                glBindTexture(GL_TEXTURE_2D, texAsteroid.id);

                glDrawElements(GL_TRIANGLES, sphere.indexCount, GL_UNSIGNED_INT, 0);
            }
        }

        // Asteroids
        for (const Asteroid& a : gAsteroids)
        {
            if (!a.active) continue;

            glm::mat4 model(1.0f);
            model = glm::translate(model, a.position);
            model = glm::scale(model, glm::vec3(a.scale));

            planetShader.setMat4("uModel", model);
            planetShader.setMat4("uMVP", projection * view * model);

            planetShader.setInt("uUseTexture", texAsteroid.id ? 1 : 0);
            planetShader.setVec3("uColor", glm::vec3(0.8f, 0.8f, 0.2f));
            glBindTexture(GL_TEXTURE_2D, texAsteroid.id);

            glDrawElements(GL_TRIANGLES, sphere.indexCount, GL_UNSIGNED_INT, 0);
        }

        glBindVertexArray(0);

        // Particles
        {
            std::vector<float> gpu;
            gpu.reserve(gParticles.size() * 7);

            for (const auto& pt : gParticles)
            {
                if (!pt.active) continue;
                float lifeNorm = clampf(pt.life / pt.maxLife, 0.0f, 1.0f);

                gpu.push_back(pt.pos.x);
                gpu.push_back(pt.pos.y);
                gpu.push_back(pt.pos.z);

                gpu.push_back(pt.color.r);
                gpu.push_back(pt.color.g);
                gpu.push_back(pt.color.b);

                gpu.push_back(lifeNorm);
            }

            if (!gpu.empty())
            {
                glDepthMask(GL_FALSE);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);

                particleShader.use();
                particleShader.setMat4("uVP", projection * view);

                glBindVertexArray(particlesMesh.vao);
                glBindBuffer(GL_ARRAY_BUFFER, particlesMesh.vbo);
                glBufferData(GL_ARRAY_BUFFER, gpu.size() * sizeof(float),
                             gpu.data(), GL_DYNAMIC_DRAW);

                glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(gpu.size() / 7));

                glBindVertexArray(0);

                glDisable(GL_BLEND);
                glDepthMask(GL_TRUE);
            }
        }

        // UI
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        drawUIQuad(uiQuad, uiShader,
                   panelX, 0.0f, panelWidth, static_cast<float>(height),
                   width, height,
                   0.05f, 0.05f, 0.08f, 1.0f);

        for (size_t i = 0; i < planets.size(); ++i)
        {
            float by = buttonYStart + static_cast<float>(i) * (buttonHeight + buttonMargin);
            const Planet& p = planets[i];

            float r = 0.2f, g = 0.2f, b = 0.3f;
            if (static_cast<int>(i) == gSelectedPlanetIndex) { r = 0.3f; g = 0.4f; b = 0.6f; }
            if (!p.alive) { r = 0.2f; g = 0.05f; b = 0.05f; }

            drawUIQuad(uiQuad, uiShader,
                       buttonX, by, buttonW, buttonHeight,
                       width, height,
                       r, g, b, 1.0f);
        }

        float orbitSliderY = slidersStartY;
        drawUIQuad(uiQuad, uiShader,
                   sliderX, orbitSliderY, sliderW, sliderH,
                   width, height,
                   0.15f, 0.15f, 0.2f, 1.0f);

        float tOrbit = (gOrbitSpeedFactor - orbitMin) / (orbitMax - orbitMin);
        tOrbit = clampf(tOrbit, 0.0f, 1.0f);
        drawUIQuad(uiQuad, uiShader,
                   sliderX, orbitSliderY, sliderW * tOrbit, sliderH,
                   width, height,
                   0.3f, 0.7f, 0.3f, 1.0f);

        float asteroidSliderY = slidersStartY + sliderH + 20.0f;
        drawUIQuad(uiQuad, uiShader,
                   sliderX, asteroidSliderY, sliderW, sliderH,
                   width, height,
                   0.15f, 0.15f, 0.2f, 1.0f);

        float tAst = (gAsteroidSpeedFactor - asteroidMin) / (asteroidMax - asteroidMin);
        tAst = clampf(tAst, 0.0f, 1.0f);
        drawUIQuad(uiQuad, uiShader,
                   sliderX, asteroidSliderY, sliderW * tAst, sliderH,
                   width, height,
                   0.7f, 0.6f, 0.3f, 1.0f);

        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // Cleanup
    glDeleteVertexArrays(1, &sphere.vao);
    glDeleteBuffers(1, &sphere.vbo);
    glDeleteBuffers(1, &sphere.ebo);

    glDeleteVertexArrays(1, &orbit.vao);
    glDeleteBuffers(1, &orbit.vbo);

    glDeleteVertexArrays(1, &uiQuad.vao);
    glDeleteBuffers(1, &uiQuad.vbo);

    glDeleteVertexArrays(1, &bgQuad.vao);
    glDeleteBuffers(1, &bgQuad.vbo);
    glDeleteBuffers(1, &bgQuad.ebo);

    glDeleteVertexArrays(1, &particlesMesh.vao);
    glDeleteBuffers(1, &particlesMesh.vbo);

    glfwTerminate();
    return 0;
}
