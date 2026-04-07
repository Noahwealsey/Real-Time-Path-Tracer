#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <mutex>
#include <cmath>
#include <algorithm>
#include <random>
#include <fstream>
#include <string>
#include <thread>

struct Vec3 {
    double x, y, z;
    Vec3(double x = 0, double y = 0, double z = 0) : x(x), y(y), z(z) {}
    Vec3 operator+(const Vec3& v) const { return { x + v.x, y + v.y, z + v.z }; }
    Vec3 operator-(const Vec3& v) const { return { x - v.x, y - v.y, z - v.z }; }
    Vec3 operator*(const Vec3& v) const { return { x * v.x, y * v.y, z * v.z }; }
    Vec3 operator*(double t)      const { return { x * t,   y * t,   z * t }; }
    Vec3 operator/(double t)      const { return { x / t,   y / t,   z / t }; }
    Vec3& operator+=(const Vec3& v) { x += v.x; y += v.y; z += v.z; return *this; }
    Vec3& operator-=(const Vec3& v) { x -= v.x; y -= v.y; z -= v.z; return *this; }
    double dot(const Vec3& v)     const { return x * v.x + y * v.y + z * v.z; }
    Vec3 cross(const Vec3& v)     const { return { y * v.z - z * v.y, z * v.x - x * v.z, x * v.y - y * v.x }; }
    Vec3 normalize() const {
        double len = std::sqrt(dot(*this));
        return len < 1e-8 ? *this : *this / len;
    }
};

struct Ray { Vec3 origin, dir; Ray(Vec3 o, Vec3 d) : origin(o), dir(d.normalize()) {} };
struct Sphere {
    Vec3 center, emission, color; double radius;
    Sphere(Vec3 c, double r, Vec3 e, Vec3 col) : center(c), radius(r), emission(e), color(col) {}
};

static const std::vector<Sphere> SPHERES = {
    Sphere(Vec3(0,-100.5,-1), 100, Vec3(0,0,0),    Vec3(0.8,0.8,0.8)),
    Sphere(Vec3(0,  0,  -1),  0.5, Vec3(0,0,0),    Vec3(0.8,0.2,0.2)),
    Sphere(Vec3(1,  0,  -1),  0.5, Vec3(0,0,0),    Vec3(0.2,0.8,0.2)),
    Sphere(Vec3(-1,  0,  -1),  0.5, Vec3(0,0,0),    Vec3(0.2,0.2,0.8)),
    Sphere(Vec3(0,  2.0,-2), 0.25, Vec3(12,12,12), Vec3(0.5,0.8,0.7)),
};

struct Camera {
	Vec3 pos = Vec3(0, 0, 2);
	double yaw = 0, pitch = 0;
    double fov = 1.0;

    void buildBasis(Vec3& forward, Vec3& right, Vec3& up) const {
        forward = Vec3(
            cos(pitch) * sin(yaw),
            sin(pitch),
            -cos(pitch) * cos(yaw)
        ).normalize();
        right = Vec3(0, 1, 0).cross(forward).normalize();
        up = forward.cross(right);
	}
       

};

namespace {
    thread_local std::mt19937 tl_rng{ std::random_device{}() };
    std::uniform_real_distribution<double> tl_uni{ 0.0, 1.0 };
    inline double rnd() { return tl_uni(tl_rng); }
}

class Renderer {
public:
    Renderer(int w, int h) : width(w), height(h), accum(w* h), frame(w*h),  samples(0) {}

    void setCamera(const Camera& cam) {
		std::lock_guard<std::mutex> lock(camMtx);
		camera = cam;
		camera.buildBasis(camForward, camRight, camUp);
    }

    void step() {

        Vec3   fwd, rgt, upv;
        Vec3   pos;
        double fov;
        {
            std::lock_guard<std::mutex> lk(camMtx);
            fwd = camForward;
            rgt = camRight;
            upv = camUp;
            pos = camera.pos;
            fov = camera.fov;
        }


		int maxThreadCount = std::thread::hardware_concurrency();
		int chunkSize = (height + maxThreadCount - 1) / maxThreadCount;
		std::vector<std::thread> threads;

		threads.reserve(maxThreadCount);

        const double aspect = (double)width / height;
        for (int i = 0; i < maxThreadCount; i++) {
            int startY = i * chunkSize;
            int endY = std::min(startY + chunkSize, height);

            threads.emplace_back([this, startY, endY, aspect, fov,
                pos, fwd, rgt, upv](){

                for (int j = startY; j < endY; j++) {
                    for (int i = 0; i < width; i++)
                    {
                        double u = (i + rnd()) / width;
                        double v = (j + rnd()) / height;
                        double px = (2.0 * u - 1.0) * aspect/fov;
                        double py = (1.0 - 2.0 * v)/fov;

                        Vec3 dir = (fwd + rgt * px + upv * py).normalize();
                        Ray  ray(pos, dir);
                        frame[j * width + i] = trace(ray, 0);
                    }
                }
				std::lock_guard<std::mutex> lock(mtx);
                for (int j = startY; j < endY; j++)
                    for (int i = 0; i < width; i++)
                        accum[j * width + i] += frame[j * width + i];

			});
  
        }
        for (auto& t : threads) {
            t.join();
        }
		samples++;
       
    }

    // Convert float accum buffer -> 8-bit RGBA for SFML texture
    std::vector<uint8_t> getPixelsRGBA() {
        std::lock_guard<std::mutex> lock(mtx);
        std::vector<uint8_t> pixels(width * height * 4);
        double inv = samples > 0 ? 1.0 / samples : 1.0;
        for (int k = 0; k < width* height; k++) {
            pixels[k * 4 + 0] = toU8(accum[k].x * inv);
            pixels[k * 4 + 1] = toU8(accum[k].y * inv);
            pixels[k * 4 + 2] = toU8(accum[k].z * inv);
            pixels[k * 4 + 3] = 255;
        }
        return pixels;
    }

    void reset() {
        std::lock_guard<std::mutex> lock(mtx);
        std::fill(accum.begin(), accum.end(), Vec3{});
        samples = 0;
    }

    void savePNG(const std::string& filename) {
        std::lock_guard<std::mutex> lock(mtx);
        std::ofstream f(filename + ".ppm");
        f << "P3\n" << width << " " << height << "\n255\n";
        double inv = samples > 0 ? 1.0 / samples : 1.0;
        for (int k = 0; k < width * height; k++) {
            f << toU8(accum[k].x * inv) << " "
                << toU8(accum[k].y * inv) << " "
                << toU8(accum[k].z * inv) << "\n";
        }
    }

    int getSamples() const { return samples; }

private:
    int width, height;
    std::vector<Vec3> accum;
	std::vector<Vec3> frame;
    int samples;
    std::mutex mtx;

    //Camera States
	std::mutex camMtx;
    Camera camera;
	Vec3 camForward = Vec3(0, 0, -1);
	Vec3 camRight = Vec3(1, 0, 0);
	Vec3 camUp = Vec3(0, 1, 0);


    uint8_t toU8(double x) {
        x = std::pow(std::max(0.0, x), 1.0/2.2 ); // gamma correct
        return (uint8_t)std::min(255.0, x * 255.0);
    }

    Vec3 randomCosineDir(const Vec3& normal) {
        double r1 = rnd(), r2 = rnd();
        double phi = 2 * 3.14159265358979 * r1;
        double sin_theta = std::sqrt(r2);
        double cos_theta = std::sqrt(1.0 - r2);
        Vec3 a = (std::abs(normal.x) > 0.1) ? Vec3(0, 1, 0) : Vec3(1, 0, 0);
        Vec3 u = a.cross(normal).normalize();
        Vec3 v = normal.cross(u);
        return (u * (std::cos(phi) * sin_theta) + v * (std::sin(phi) * sin_theta) + normal * cos_theta).normalize();
    }

    bool intersect(const Ray& ray, double& t, int& id) {
        t = 1e20; id = -1;
        for (int i = 0; i < (int)SPHERES.size(); i++) {
            const Sphere& s = SPHERES[i];
            Vec3 oc = ray.origin - s.center;
            double b = oc.dot(ray.dir);
            double c = oc.dot(oc) - s.radius * s.radius;
            double disc = b * b -  c;
            if (disc > 0) {
                double sq = std::sqrt(disc);
                double t1 = (-b - sq) ;
                double t2 = (-b + sq) ;
                if (t1 > 0.001 && t1 < t) { t = t1; id = i; }
                if (t2 > 0.001 && t2 < t) { t = t2; id = i; }
            }
        }
        return id != -1;
    }

    Vec3 trace(const Ray& ray, int depth) {
        if (depth > 50) return {};
        double t; int id;
        if (!intersect(ray, t, id)) return Vec3(0.2, 0.4, 0.8);
        const Sphere& sp = SPHERES[id];
        Vec3 hit = ray.origin + ray.dir * t;
        Vec3 norm = (hit - sp.center).normalize();
        Vec3 L = sp.emission;
        double p = std::max({ sp.color.x, sp.color.y, sp.color.z });
        if (depth > 6)
            { if (rnd() > p) 
                return L; 
            }
        else p = 1.0;
        Vec3 nextDir = randomCosineDir(norm);
        if (nextDir.dot(norm) < 0) nextDir = nextDir * -1.0;
        return L + sp.color * (1.0 / p) * trace(Ray(hit, nextDir), depth + 1);
    }
};
