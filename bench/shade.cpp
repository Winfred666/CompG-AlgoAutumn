#include "drawing.hpp"
#include <FSD_Base64.hxx>
#include <gp_XYZ.hxx>
#include <png.h>
#include <algorithm>
#include <limits>

struct Vertex {
    double x, y, z, gray;
};

using Triangle = std::array<int, 3>;

static unsigned char ray(double x, double y, const std::vector<Vertex>& vertices,
                         const std::vector<Triangle>& triangles) {
    double depth = -std::numeric_limits<double>::infinity(), gray = 255;
    for (auto [i, j, k] : triangles) {
        const auto& a = vertices[i];
        const auto& b = vertices[j];
        const auto& c = vertices[k];
        double det = (b.x-a.x)*(c.y-a.y) - (c.x-a.x)*(b.y-a.y);
        if (!det) continue;
        double u = ((x-a.x)*(c.y-a.y) - (y-a.y)*(c.x-a.x)) / det;
        double v = ((y-a.y)*(b.x-a.x) - (x-a.x)*(b.y-a.y)) / det;
        double w = 1-u-v;
        if (u < 0 || v < 0 || w < 0) continue;
        double z = w*a.z + u*b.z + v*c.z;
        if (z > depth) {
            depth = z;
            gray = w*a.gray + u*b.gray + v*c.gray;
        }
    }
    return std::lround(gray);
}

std::string diffuse(const Scene& scene, Frame frame) {
    constexpr int width = 2048, tile = 8, cols = width / tile;
    int height = std::lround(width * frame.height / frame.width);
    std::vector<std::vector<Triangle>> bins(cols * ((height+tile-1)/tile));
    std::vector<Vertex> vertices;
    auto add = [&](int i, int j, int k) {
        const auto& a = vertices[i];
        const auto& b = vertices[j];
        const auto& c = vertices[k];
        int x0 = std::max(0, int(std::min({a.x,b.x,c.x})));
        int y0 = std::max(0, int(std::min({a.y,b.y,c.y})));
        int x1 = std::min(width-1, int(std::max({a.x,b.x,c.x})));
        int y1 = std::min(height-1, int(std::max({a.y,b.y,c.y})));
        if (x0 > x1 || y0 > y1) return;
        for (int y = y0/tile; y <= y1/tile; ++y)
            for (int x = x0/tile; x <= x1/tile; ++x)
                bins[y*cols+x].push_back({i,j,k});
    };
    const auto light = gp_XYZ(-0.5, 0.6, 0.75).Normalized();
    int d = scene.mesh.stride, n = d-1;
    for (const auto& grid : scene.projected) {
        auto point = [&](int i, int j) {
            auto p = grid[std::clamp(i,0,n)*d + std::clamp(j,0,n)];
            return gp_XYZ(p.x,p.y,p.z);
        };
        for (int i = 0; i <= n; ++i)
            for (int j = 0; j <= n; ++j) {
                auto du = point(i+1,j) - point(i-1,j);
                auto dv = point(i,j+1) - point(i,j-1);
                auto normal = du.Crossed(dv);
                if (normal.Z() < 0) normal.Reverse();
                double intensity = normal.SquareModulus() ? normal.Normalized().Dot(light) : 0;
                auto p = point(i,j);
                int b = vertices.size();
                vertices.push_back({(p.X()-frame.left)*width/frame.width,
                                    (-p.Y()-frame.top)*height/frame.height,
                                    p.Z(), 186 + 61*std::max(0.,intensity)});
                if (i && j) {
                    add(b-d-1, b-1, b);
                    add(b-d-1, b, b-d);
                }
            }
    }
    std::vector<unsigned char> pixels(width*height);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            pixels[y*width+x] = ray(x+0.5, y+0.5, vertices, bins[y/tile*cols+x/tile]);
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = width;
    image.height = height;
    image.format = PNG_FORMAT_GRAY;
    size_t size = PNG_IMAGE_PNG_SIZE_MAX(image);
    std::vector<unsigned char> png(size);
    if (!png_image_write_to_memory(&image, png.data(), &size, 0, pixels.data(), 0, nullptr))
        throw std::runtime_error(image.message);
    return FSD_Base64::Encode(png.data(), size).ToCString();
}
