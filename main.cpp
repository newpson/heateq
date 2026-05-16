#include <algorithm>
#include <cassert>
#include <cstddef>
#include <format>
#include <glm/glm.hpp>
#include <iostream>
#include <stdexcept>

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#include "imgui.h"
#include "implot3d.h"

// #define SCHEME_EXPLICIT

static unsigned char gui_font_data[] = {
#embed "DroidSans.ttf"
};

using MPoint = glm::vec<3, double>;
using usize = std::size_t;

// static const usize num_points = 20; // N
// static const double STEP_X = 1.0 / num_points;
// static const usize num_layers = 50;
// static const double STEP_T = 0.0002;

// static const usize NUM_EDGES = 7;
// static const usize NUM_VERTICALS = 7;
// static const usize NUM_HORIZONTALS = 3;

static const MPoint POINTS[] = {
    { 0.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 }, { 1.0, 0.0, 0.0 }, { 1.0, 1.0, 0.0 },
    { 1.866025404, 0.5, 0.0 }, { 2.732050808, 0.0, 0.0 }, { 2.732050808, 1.0, 0.0 }
};

static double layer0(const MPoint &at)
{
    return at.x * at.x / 2.0 + std::sin(at.y) + 0.5;
    // return 1.0;
}

static double smoothstep(const double percent)
{
    return 3.0 * percent * percent - 2.0 * percent * percent * percent;
}

static MPoint point_on_line(const MPoint &a, const MPoint &b, const double percent)
{
    const MPoint ba = b - a;
    return a + ba * percent;
}

struct Matrix {
    static constexpr usize num_edges = 7;
    static constexpr usize num_verticals = 7;
    static constexpr usize num_horizontals = 3;
    const usize num_points;
    const usize num_layers;
    const usize n;
    const double time_step;
    const double step_x;
    double **coeffs_main;
    double *data_main;
    double **coeffs_top;
    double *data_top;
    double **coeffs_bottom;
    double *data_bottom;
    double ***coeffs_vert;
    double **data_vert_p;
    double *data_vert;
    double ***coeffs_horiz;
    double **data_horiz_p;
    double *data_horiz;
    MPoint ***graph;
    MPoint **data_graph_p;
    MPoint *data_graph;
    MPoint **graph_plane;
    MPoint *data_graph_plane;

    void graph_initialize()
    {
        for (usize i = 0; i < num_points; ++i) {
            const double percent = (double)i / n;
            graph_plane[0][i] = point_on_line(POINTS[1], POINTS[3], percent);
            graph_plane[1][i] = point_on_line(POINTS[0], POINTS[2], percent);
            graph_plane[2][i] = point_on_line(POINTS[3], POINTS[2], percent);
            graph_plane[3][i] = point_on_line(POINTS[3], POINTS[4], percent);
            graph_plane[4][i] = point_on_line(POINTS[2], POINTS[4], percent);
            graph_plane[5][i] = point_on_line(POINTS[4], POINTS[6], percent);
            graph_plane[6][i] = point_on_line(POINTS[4], POINTS[5], percent);
        }

        for (usize i = 0; i < num_points; ++i) {
            const double percent = (double)i / (num_points - 1);
            graph[0][0][i] = {0.0, 0.0, smoothstep(percent) * layer0(graph_plane[0][i])};
            graph[1][0][i] = {0.0, 0.0, smoothstep(percent) * layer0(graph_plane[1][i])};
            graph[2][0][i] = {0.0, 0.0, layer0(graph_plane[2][i])};
            graph[3][0][i] = {0.0, 0.0, layer0(graph_plane[3][i])};
            graph[4][0][i] = {0.0, 0.0, layer0(graph_plane[4][i])};
            graph[5][0][i] = {0.0, 0.0, smoothstep(1.0 - percent) * layer0(graph_plane[5][i])};
            graph[6][0][i] = {0.0, 0.0, smoothstep(1.0 - percent) * layer0(graph_plane[6][i])};
        }
    }

    Matrix(const usize num_points, const usize num_layers, const double time_step = 0.002):
        num_points(num_points), num_layers(num_layers), n(num_points - 1), time_step(time_step), step_x(1.0 / num_points)
    {
        assert(num_points >= 6);
        data_main = new double[num_edges * num_points];
        data_top = new double[num_edges * num_points];
        data_bottom = new double[num_edges * num_points];
        data_vert = new double[num_verticals * num_edges * num_points];
        data_horiz = new double[num_horizontals * num_edges * num_points];
        data_graph = new MPoint[num_edges * num_layers * num_points];
        data_graph_plane = new MPoint[num_edges * num_points];
        data_vert_p = new double *[num_verticals * num_edges];
        data_horiz_p = new double *[num_horizontals * num_edges];
        data_graph_p = new MPoint *[num_edges * num_layers];
        coeffs_main = new double *[num_edges];
        coeffs_top = new double *[num_edges];
        coeffs_bottom = new double *[num_edges];
        graph_plane = new MPoint *[num_edges];
        coeffs_vert = new double **[num_verticals];
        coeffs_horiz = new double **[num_horizontals];
        graph = new MPoint **[num_edges];
        
        MPoint *data_point_ptr = &data_graph[0];
        for (usize k = 0; k < num_edges; ++k) {
            coeffs_main[k] = &data_main[k * num_points];
            coeffs_top[k] = &data_top[k * num_points];
            coeffs_bottom[k] = &data_bottom[k * num_points];
            graph[k] = &data_graph_p[k * num_layers];
            graph_plane[k] = &data_graph_plane[k * num_points];
            for (usize j = 0; j < num_layers; ++j, data_point_ptr += num_points)
                graph[k][j] = data_point_ptr;
        }
        double *data_ptr = &data_vert[0];
        for (usize l = 0; l < num_verticals; ++l) {
            coeffs_vert[l] = &data_vert_p[l * num_edges];
            for (usize k = 0; k < num_edges; ++k, data_ptr += num_points)
                coeffs_vert[l][k] = data_ptr;
        }
        data_ptr = &data_horiz[0];
        for (usize l = 0; l < num_horizontals; ++l) {
            coeffs_horiz[l] = &data_horiz_p[l * num_edges];
            for (usize k = 0; k < num_edges; ++k, data_ptr += num_points)
                coeffs_horiz[l][k] = data_ptr;
        }
        graph_initialize();
    }

    ~Matrix()
    {
        delete[] coeffs_main;
        delete[] data_main;
        delete[] coeffs_top;
        delete[] data_top;
        delete[] coeffs_bottom;
        delete[] data_bottom;
        delete[] coeffs_vert;
        delete[] data_vert_p;
        delete[] data_vert;
        delete[] coeffs_horiz;
        delete[] data_horiz_p;
        delete[] data_horiz;
        delete[] graph;
        delete[] data_graph_p;
        delete[] data_graph;
        delete[] graph_plane;
        delete[] data_graph_plane;
    }

    void reset(const usize j)
    {
        std::fill_n(&coeffs_vert[0][0][0], num_verticals * num_edges * num_points, 0.0);
        std::fill_n(&coeffs_horiz[0][0][0], num_horizontals * num_edges * num_points, 0.0);
        for (usize k = 0; k < num_edges; ++k) {
            coeffs_main[k][0] = 1.0;
            coeffs_bottom[k][0] = 0.0;
            coeffs_top[k][0] = 0.0;
            graph[k][j][0] = {0.0, 0.0, 0.0};
            for (usize i = 1; i < num_points - 1; ++i) {
                const double r = time_step / 2.0 / step_x / step_x;
                coeffs_top[k][i] = -r;
                coeffs_main[k][i] = 1.0 + 2.0 * r;
                coeffs_bottom[k][i] = -r;
                graph[k][j][i] = r * graph[k][j - 1][i - 1] + (1.0 - 2.0 * r) * graph[k][j - 1][i] + r * graph[k][j - 1][i + 1];
            }
            coeffs_main[k][n] = 1.0;
            coeffs_bottom[k][n] = 0.0;
            coeffs_top[k][n] = 0.0;
            graph[k][j][n] = {0.0, 0.0,  0.0};
        }
        // edge 0
        coeffs_vert[0][0][n - 1] = coeffs_top[0][n - 1];
        coeffs_horiz[0][0][n - 2] = -1.0;
        coeffs_horiz[0][0][n - 1] = coeffs_bottom[0][n] = 4.0;
        coeffs_horiz[0][0][n] = coeffs_vert[0][0][n] = coeffs_main[0][n] = -9.0;
        coeffs_horiz[0][2][1] = 4.0;
        coeffs_horiz[0][2][2] = -1.0;
        coeffs_horiz[0][3][1] = 4.0;
        coeffs_horiz[0][3][2] = -1.0;
        
        // edge 1
        coeffs_vert[1][1][n - 1] = coeffs_top[1][n - 1];
        coeffs_horiz[1][1][n - 2] = -1.0;
        coeffs_horiz[1][1][n - 1] = coeffs_bottom[1][n] = 4.0;
        coeffs_horiz[1][1][n] = coeffs_vert[1][1][n] = coeffs_main[1][n] = -9.0;
        coeffs_horiz[1][2][n - 2] = -1.0;
        coeffs_horiz[1][2][n - 1] = 4.0;
        coeffs_horiz[1][4][1] = 4.0;
        coeffs_horiz[1][4][2] = -1.0;

        // edge 2
        coeffs_vert[0][2][0] = -1.0;
        coeffs_vert[2][2][0] = coeffs_main[2][0];
        coeffs_vert[2][2][1] = coeffs_bottom[2][1];
        coeffs_vert[3][2][n - 1] = coeffs_top[2][n - 1];
        coeffs_vert[1][2][n] = -1.0;
        coeffs_vert[3][2][n] = coeffs_main[2][n];
        
        // edge 3
        coeffs_vert[2][3][0] = -1.0;
        coeffs_vert[4][3][n - 1] = coeffs_top[4][n - 1];
        coeffs_horiz[2][3][n - 2] = -1.0;
        coeffs_horiz[2][3][n - 1] = coeffs_bottom[3][n] = 4.0;
        coeffs_horiz[2][3][n] = coeffs_vert[4][3][n] = coeffs_main[3][n] = -12.0;
        coeffs_horiz[2][4][n - 2] = -1.0;
        coeffs_horiz[2][4][n - 1] = 4.0;
        coeffs_horiz[2][5][1] = 4.0;
        coeffs_horiz[2][5][2] = -1.0;
        coeffs_horiz[2][6][1] = 4.0;
        coeffs_horiz[2][6][2] = -1.0;

        // edge 4
        coeffs_vert[3][4][0] = -1.0;
        coeffs_vert[5][4][n - 1] = coeffs_top[4][n - 1];
        coeffs_vert[4][4][n] = -1.0;
        coeffs_vert[5][4][n] = coeffs_main[4][n];

        // edge 5
        coeffs_vert[5][5][0] = coeffs_bottom[5][0] = -1.0;
        coeffs_vert[6][5][0] = coeffs_main[5][0];
        coeffs_vert[6][5][1] = coeffs_bottom[5][1];

        // edge 6
        coeffs_vert[6][6][0] = -1.0;
    }

    void print_diagonals()
    {
        for (usize k = 0; k < num_edges; ++k) {
            std::cout << "Edge " << k << ": " << std::endl;
            std::cout << "coeffs_top:" << std::endl;
            for (usize i = 0; i < num_points; ++i)
                std::cout << coeffs_top[k][i] << " ";
            std::cout << std::endl;
            std::cout << "coeffs_main:" << std::endl;
            for (usize i = 0; i < num_points; ++i)
                std::cout << coeffs_main[k][i] << " ";
            std::cout << std::endl;
            std::cout << "coeffs_bottom:" << std::endl;
            for (usize i = 0; i < num_points; ++i)
                std::cout << coeffs_bottom[k][i] << " ";
            std::cout << std::endl;
            std::cout << std::endl;
        }
    }

    void print_lines()
    {
        for (usize l = 0; l < num_horizontals; ++l) {
            std::cout << "Horizontal " << l << ": " << std::endl;
            for (usize k = 0; k < num_edges; ++k) {
                for (usize i = 0; i < num_points; ++i)
                    std::cout << coeffs_horiz[l][k][i] << " ";
                std::cout << std::endl;
            }
            std::cout << std::endl;
        }

        for (usize l = 0; l < num_verticals; ++l) {
            std::cout << "Vertical " << l << ": " << std::endl;
            for (usize k = 0; k < num_edges; ++k) {
                for (usize i = 0; i < num_points; ++i)
                    std::cout << coeffs_vert[l][k][i] << " ";
                std::cout << std::endl;
            }
            std::cout << std::endl;
        }
    }

    void print_values(const usize k)
    {
        for (usize k = 0; k < num_edges; ++k) {
            for (usize i = 0; i < num_points; ++i)
                std::cout << graph[k][i] << " ";
            std::cout << std::endl;
        }
    }

    void bottom_elimination_forward(const usize j)
    {
        // edge 0
        usize k = 0;
        for (usize i = 0; i < num_points - 2; ++i) {
            const double alpha = -coeffs_bottom[k][i + 1] / coeffs_main[k][i];
            coeffs_bottom[k][i + 1] = 0.0;
            coeffs_main[k][i + 1] += coeffs_top[k][i] * alpha;
            graph[k][j][i + 1] += graph[k][j][i] * alpha;
        }

        // edge 1
        ++k;
        for (usize i = 0; i < num_points - 2; ++i) {
            const double alpha = -coeffs_bottom[k][i + 1] / coeffs_main[k][i];
            coeffs_bottom[k][i + 1] = 0.0;
            coeffs_main[k][i + 1] += coeffs_top[k][i] * alpha;
            graph[k][j][i + 1] += graph[k][j][i] * alpha;
        }

        // edge 2
        ++k;
        for (usize i = 1; i < num_points - 2; ++i) {
            const double alpha = -coeffs_bottom[k][i + 1] / coeffs_main[k][i];
            coeffs_bottom[k][i + 1] = 0.0;
            coeffs_main[k][i + 1] += coeffs_top[k][i] * alpha;
            coeffs_vert[2][k][i + 1] += coeffs_vert[2][k][i] * alpha;
            graph[k][j][i + 1] += graph[k][j][i] * alpha;
        }

        // edge 3
        ++k;
        for (usize i = 0; i < num_points - 2; ++i) {
            const double alpha = -coeffs_bottom[k][i + 1] / coeffs_main[k][i];
            coeffs_bottom[k][i + 1] = 0.0;
            coeffs_main[k][i + 1] += coeffs_top[k][i] * alpha;
            coeffs_vert[2][k][i + 1] += coeffs_vert[2][k][i] * alpha;
            graph[k][j][i + 1] += graph[k][j][i] * alpha;
        }

        // edge 4
        ++k;
        for (usize i = 0; i < num_points - 2; ++i) {
            const double alpha = -coeffs_bottom[k][i + 1] / coeffs_main[k][i];
            coeffs_bottom[k][i + 1] = 0.0;
            coeffs_main[k][i + 1] += coeffs_top[k][i] * alpha;
            coeffs_vert[3][k][i + 1] += coeffs_vert[3][k][i] * alpha;
            graph[k][j][i + 1] += graph[k][j][i] * alpha;
        }

        // edge 5
        ++k;
        for (usize i = 1; i < num_points - 2; ++i) {
            const double alpha = -coeffs_bottom[k][i + 1] / coeffs_main[k][i];
            coeffs_bottom[k][i + 1] = 0.0;
            coeffs_main[k][i + 1] += coeffs_top[k][i] * alpha;
            coeffs_vert[6][k][i + 1] += coeffs_vert[6][k][i] * alpha;
            graph[k][j][i + 1] += graph[k][j][i] * alpha;
        }

        // edge 6
        ++k;
        for (usize i = 0; i < num_points - 2; ++i) {
            const double alpha = -coeffs_bottom[k][i + 1] / coeffs_main[k][i];
            coeffs_bottom[k][i + 1] = 0.0;
            coeffs_main[k][i + 1] += coeffs_top[k][i] * alpha;
            coeffs_vert[6][k][i + 1] += coeffs_vert[6][k][i] * alpha;
            graph[k][j][i + 1] += graph[k][j][i] * alpha;
        }
    }

    void top_elimination_backward(const usize j)
    {
        const usize n = num_points - 1;
        // edge 6
        usize k = 6;
        for (usize i = n; i > 1; --i) {
            const double alpha = -coeffs_top[k][i - 1] / coeffs_main[k][i];
            coeffs_top[k][i - 1] = 0.0;
            coeffs_vert[6][k][i - 1] += coeffs_vert[6][k][i] * alpha;
            graph[k][j][i - 1] += graph[k][j][i] * alpha;
        }

        // edge 5
        --k;
        for (usize i = n; i > 1; --i) {
            const double alpha = -coeffs_top[k][i - 1] / coeffs_main[k][i];
            coeffs_top[k][i - 1] = 0.0;
            coeffs_vert[6][k][i - 1] += coeffs_vert[6][k][i] * alpha;
            graph[k][j][i - 1] += graph[k][j][i] * alpha;
        }
        coeffs_bottom[k][1] = coeffs_vert[6][k][1];

        // edge 4
        --k;
        for (usize i = n - 1; i > 1; --i) {
            const double alpha = -coeffs_top[k][i - 1] / coeffs_main[k][i];
            coeffs_top[k][i - 1] = 0.0;
            coeffs_vert[3][k][i - 1] += coeffs_vert[3][k][i] * alpha;
            coeffs_vert[5][k][i - 1] += coeffs_vert[5][k][i] * alpha;
            graph[k][j][i - 1] += graph[k][j][i] * alpha;
        }

        // edge 3
        --k;
        for (usize i = n - 1; i > 1; --i) {
            const double alpha = -coeffs_top[k][i - 1] / coeffs_main[k][i];
            coeffs_top[k][i - 1] = 0.0;
            coeffs_vert[2][k][i - 1] += coeffs_vert[2][k][i] * alpha;
            coeffs_vert[4][k][i - 1] += coeffs_vert[4][k][i] * alpha;
            graph[k][j][i - 1] += graph[k][j][i] * alpha;
        }

        // edge 2
        --k;
        for (usize i = n - 1; i > 1; --i) {
            const double alpha = -coeffs_top[k][i - 1] / coeffs_main[k][i];
            coeffs_top[k][i - 1] = 0.0;
            coeffs_vert[2][k][i - 1] += coeffs_vert[2][k][i] * alpha;
            coeffs_vert[3][k][i - 1] += coeffs_vert[3][k][i] * alpha;
            graph[k][j][i - 1] += graph[k][j][i] * alpha;
        }
        coeffs_bottom[k][1] = coeffs_vert[2][k][1];

        // edge 1
        --k;
        for (usize i = n - 1; i > 1; --i) {
            const double alpha = -coeffs_top[k][i - 1] / coeffs_main[k][i];
            coeffs_top[k][i - 1] = 0.0;
            coeffs_vert[1][k][i - 1] += coeffs_vert[1][k][i] * alpha;
            graph[k][j][i - 1] += graph[k][j][i] * alpha;
        }

        // edge 0
        --k;
        for (usize i = n - 1; i > 1; --i) {
            const double alpha = -coeffs_top[k][i - 1] / coeffs_main[k][i];
            coeffs_top[k][i - 1] = 0.0;
            coeffs_vert[0][k][i - 1] += coeffs_vert[0][k][i] * alpha;
            graph[k][j][i - 1] += graph[k][j][i] * alpha;
        }
    }

    void horizontal_elimination(const usize j)
    {
        const usize n = num_points - 1;
        // edge 0
        usize k = 0;
        for (usize i = n - 2; i <= n - 1; ++i) {
            const double alpha = -coeffs_horiz[0][k][i] / coeffs_main[k][i];
            coeffs_horiz[0][k][i] = 0.0;
            coeffs_vert[0][k][n] += coeffs_vert[0][k][i] * alpha;
            graph[k][j][n] += graph[k][j][i] * alpha;
        }
        coeffs_horiz[0][k][n] = coeffs_main[k][n] = coeffs_vert[0][k][n];
        coeffs_bottom[k][n] = 0.0;

        // edge 1
        ++k;
        for (usize i = n - 2; i <= n - 1; ++i) {
            const double alpha = -coeffs_horiz[1][k][i] / coeffs_main[k][i];
            coeffs_horiz[1][k][i] = 0.0;
            coeffs_vert[1][k][n] += coeffs_vert[1][k][i] * alpha;
            graph[k][j][n] += graph[k][j][i] * alpha;
        }
        coeffs_horiz[1][k][n] = coeffs_main[k][n] = coeffs_vert[1][k][n];
        coeffs_bottom[k][n] = 0.0;

        // edge 2
        ++k;
        for (usize i = 1; i <= 2; ++i) {
            const double alpha = -coeffs_horiz[0][k][i] / coeffs_main[k][i];
            coeffs_horiz[0][k][i] = 0.0;
            coeffs_vert[2][0][n] += coeffs_vert[2][k][i] * alpha;
            coeffs_vert[3][0][n] += coeffs_vert[3][k][i] * alpha;
            graph[0][j][n] += graph[k][j][i] * alpha;
        }
        coeffs_horiz[0][k][0] = coeffs_vert[2][0][n];
        coeffs_horiz[0][k][n] = coeffs_vert[3][0][n];
        for (usize i = n - 2; i <= n - 1; ++i) {
            const double alpha = -coeffs_horiz[1][k][i] / coeffs_main[k][i];
            coeffs_horiz[1][k][i] = 0.0;
            coeffs_vert[2][1][n] += coeffs_vert[2][k][i] * alpha;
            coeffs_vert[3][1][n] += coeffs_vert[3][k][i] * alpha;
            graph[k - 1][j][n] += graph[k][j][i] * alpha;
        }
        coeffs_horiz[1][k][0] = coeffs_top[k - 1][n] = coeffs_vert[2][1][n];
        coeffs_horiz[1][k][n] = coeffs_vert[3][1][n];

        // edge 3
        ++k;
        for (usize i = 1; i <= 2; ++i) {
            const double alpha = -coeffs_horiz[0][k][i] / coeffs_main[k][i];
            coeffs_horiz[0][k][i] = 0.0;
            coeffs_vert[2][0][n] += coeffs_vert[2][k][i] * alpha;
            coeffs_vert[4][0][n] += coeffs_vert[4][k][i] * alpha;
            graph[0][j][n] += graph[k][j][i] * alpha;
        }
        coeffs_horiz[0][k - 1][0] = coeffs_vert[2][0][n];
        coeffs_horiz[0][k][n] = coeffs_vert[4][0][n];
        for (usize i = n - 2; i <= n - 1; ++i) {
            const double alpha = -coeffs_horiz[2][k][i] / coeffs_main[k][i];
            coeffs_horiz[2][k][i] = 0.0;
            coeffs_vert[2][k][n] += coeffs_vert[2][k][i] * alpha;
            coeffs_vert[4][k][n] += coeffs_vert[4][k][i] * alpha;
            graph[k][j][n] += graph[k][j][i] * alpha;
        }
        coeffs_horiz[2][k - 1][0] = coeffs_vert[2][k][n];
        coeffs_horiz[2][k][n] = coeffs_main[k][n] = coeffs_vert[4][k][n];
        coeffs_bottom[k][n] = 0.0;

        // edge 4
        ++k;
        for (usize i = 1; i <= 2; ++i) {
            const double alpha = -coeffs_horiz[1][k][i] / coeffs_main[k][i];
            coeffs_horiz[1][k][i] = 0.0;
            coeffs_vert[3][1][n] += coeffs_vert[3][k][i] * alpha;
            coeffs_vert[5][1][n] += coeffs_vert[5][k][i] * alpha;
            graph[1][j][n] += graph[k][j][i] * alpha;
        }
        coeffs_horiz[1][2][n] = coeffs_vert[3][1][n];
        coeffs_horiz[1][k][n] = coeffs_vert[5][1][n];
        for (usize i = n - 2; i <= n - 1; ++i) {
            const double alpha = -coeffs_horiz[2][k][i] / coeffs_main[k][i];
            coeffs_horiz[2][k][i] = 0.0;
            coeffs_vert[3][k - 1][n] += coeffs_vert[3][k][i] * alpha;
            coeffs_vert[5][k - 1][n] += coeffs_vert[5][k][i] * alpha;
            graph[k - 1][j][n] += graph[k][j][i] * alpha;
        }
        coeffs_horiz[2][k - 2][n] = coeffs_vert[3][k - 1][n];
        coeffs_horiz[2][k][n] = coeffs_vert[5][k - 1][n];

        // edge 5
        ++k;
        for (usize i = 1; i <= 2; ++i) {
            const double alpha = -coeffs_horiz[2][k][i] / coeffs_main[k][i];
            coeffs_horiz[2][k][i] = 0.0;
            coeffs_vert[6][k - 2][n] += coeffs_vert[6][k][i] * alpha;
            graph[k - 2][j][n] += graph[k][j][i] * alpha;
        }
        coeffs_horiz[2][k][0] = coeffs_vert[6][k - 2][n];

        // edge 6
        ++k;
        for (usize i = 1; i <= 2; ++i) {
            const double alpha = -coeffs_horiz[2][k][i] / coeffs_main[k][i];
            coeffs_horiz[2][k][i] = 0.0;
            coeffs_vert[6][k - 3][n] += coeffs_vert[6][k][i] * alpha;
            graph[k - 3][j][n] += graph[k][j][i] * alpha;
        }
        coeffs_horiz[2][k][0] = coeffs_vert[6][k - 3][n];
    }

    void vertical_elimination_forward(const usize j) {
        const usize n = num_points - 1;
        // vertical 0
        {
            const double alpha = -coeffs_vert[0][2][0] / coeffs_main[0][n];
            coeffs_vert[0][2][0] = 0.0;
            coeffs_vert[2][2][0] += coeffs_vert[2][0][n] * alpha;
            coeffs_main[2][0] = coeffs_vert[2][2][0];
            coeffs_vert[3][2][0] += coeffs_vert[3][0][n] * alpha;
            coeffs_vert[4][2][0] += coeffs_vert[4][0][n] * alpha;
            graph[2][j][0] += graph[0][j][n] * alpha;
        }
        // vertical 1
        {
            const double alpha = -coeffs_vert[1][2][n] / coeffs_main[1][n];
            coeffs_vert[1][2][n] = 0.0;
            coeffs_vert[2][2][n] += coeffs_vert[2][1][n] * alpha;
            coeffs_vert[3][2][n] += coeffs_vert[3][1][n] * alpha;
            coeffs_main[3][n] = coeffs_vert[3][2][n];
            coeffs_vert[5][2][n] += coeffs_vert[5][1][n] * alpha;
            graph[2][j][n] += graph[1][j][n] * alpha;
        }
        // vertical 2
        {
            // edge 2
            for (usize i = 1; i < num_points; ++i) {
                const double alpha = -coeffs_vert[2][2][i] / coeffs_main[2][0];
                coeffs_vert[2][2][i] = 0.0;
                coeffs_vert[3][2][i] += coeffs_vert[3][2][0] * alpha;
                coeffs_vert[4][2][i] += coeffs_vert[4][2][0] * alpha;
                graph[2][j][i] += graph[2][j][0] * alpha;
            }
            coeffs_bottom[2][1] = coeffs_vert[2][2][1];
            coeffs_top[2][n - 1] = coeffs_vert[3][2][n - 1];
            coeffs_main[2][n] = coeffs_vert[3][2][n];
            // edge 3
            for (usize i = 0; i < num_points; ++i) {
                const double alpha = -coeffs_vert[2][3][i] / coeffs_main[2][0];
                coeffs_vert[2][3][i] = 0.0;
                coeffs_vert[3][3][i] += coeffs_vert[3][2][0] * alpha;
                coeffs_vert[4][3][i] += coeffs_vert[4][2][0] * alpha;
                graph[3][j][i] += graph[2][j][0] * alpha;
            }
            coeffs_bottom[3][0] = coeffs_vert[3][3][0];
            coeffs_top[3][n - 1] = coeffs_vert[4][3][n - 1];
            coeffs_horiz[2][2][0] = coeffs_vert[2][3][n];
            coeffs_horiz[2][2][n] = coeffs_vert[3][3][n];
            coeffs_horiz[2][2][n] = coeffs_vert[3][3][n];
            coeffs_horiz[2][3][n] = coeffs_main[3][n] = coeffs_vert[4][3][n];
        }
        // vertical 3
        {
            // edge 3
            for (usize i = 0; i < num_points; ++i) {
                const double alpha = -coeffs_vert[3][3][i] / coeffs_vert[3][2][n];
                coeffs_vert[3][3][i] = 0.0;
                coeffs_vert[4][3][i] += coeffs_vert[4][2][n] * alpha;
                coeffs_vert[5][3][i] += coeffs_vert[5][2][n] * alpha;
                graph[3][j][i] += graph[2][j][n] * alpha;
            }
            coeffs_bottom[3][0] = coeffs_vert[3][3][0];
            coeffs_top[3][n - 1] = coeffs_vert[4][3][n - 1];
            coeffs_horiz[2][2][n] = coeffs_vert[3][3][n];
            coeffs_horiz[2][3][n] = coeffs_main[3][n] = coeffs_vert[4][3][n];
            coeffs_horiz[2][4][n] = coeffs_vert[5][3][n];
            // edge 4
            for (usize i = 0; i < num_points - 1; ++i) {
                const double alpha = -coeffs_vert[3][4][i] / coeffs_vert[3][2][n];
                coeffs_vert[3][4][i] = 0.0;
                coeffs_vert[4][4][i] += coeffs_vert[4][2][n] * alpha;
                coeffs_vert[5][4][i] += coeffs_vert[5][2][n] * alpha;
                graph[4][j][i] += graph[2][j][n] * alpha;
            }
            coeffs_bottom[4][0] = coeffs_vert[4][4][0];
            coeffs_top[4][n - 1] = coeffs_vert[5][4][n - 1];
        }
        // vertical 4
        {
            for (usize i = 0; i < num_points; ++i) {
                const double alpha = -coeffs_vert[4][4][i] / coeffs_vert[4][3][n];
                coeffs_vert[4][4][i] = 0.0;
                coeffs_vert[5][4][i] += coeffs_vert[5][3][n] * alpha;
                coeffs_vert[6][4][i] += coeffs_vert[6][3][n] * alpha;
                graph[4][j][i] += graph[3][j][n] * alpha;
            }
            coeffs_bottom[4][0] = coeffs_vert[4][4][0];
            coeffs_top[4][n - 1] = coeffs_vert[5][4][n - 1];
            coeffs_main[4][n] = coeffs_vert[5][4][n];
            coeffs_top[4][n] = coeffs_vert[6][4][n];
        }
        // vertical 5
        {
            const double alpha = -coeffs_vert[5][5][0] / coeffs_vert[5][4][n];
            coeffs_vert[5][5][0] = coeffs_bottom[5][0] = 0.0;
            coeffs_vert[6][5][0] += coeffs_vert[6][4][n] * alpha;
            coeffs_main[5][0] = coeffs_vert[6][5][0];
            graph[5][j][0] += graph[4][j][n] * alpha;
        }
        // vertical 6
        {
            for (usize i = 1; i < num_points - 1; ++i) {
                const double alpha = -coeffs_vert[6][5][i] / coeffs_vert[6][5][0];
                coeffs_vert[6][5][i] = 0.0;
                graph[5][j][i] += graph[5][j][0] * alpha;
            }
            coeffs_bottom[5][1] = coeffs_vert[6][5][1];
            for (usize i = 0; i < num_points - 1; ++i) {
                const double alpha = -coeffs_vert[6][6][i] / coeffs_vert[6][5][0];
                coeffs_vert[6][6][i] = 0.0;
                graph[6][j][i] += graph[5][j][0] * alpha;
            }
        }
    }

    void vertical_elimination_backward(const usize j)
    {
        // HACK: (overflow loop condition)
        const usize n = num_points - 1;

        // vertical 6
        for (usize i = n; i < num_points; --i) {
            const double alpha = -coeffs_vert[6][4][i] / coeffs_main[5][0];
            coeffs_vert[6][4][i] = 0.0;
            graph[4][j][i] += graph[5][j][0] * alpha;
        }
        coeffs_top[4][n] = coeffs_vert[6][4][n];
        {
            const double alpha = -coeffs_vert[6][3][n] / coeffs_main[5][0];
            coeffs_vert[6][3][n] = coeffs_horiz[2][5][0] = 0.0;
            graph[3][j][n] += graph[5][j][0] * alpha;
        }

        // vertical 5
        for (usize i = n - 1; i < num_points; --i) {
            const double alpha = -coeffs_vert[5][4][i] / coeffs_vert[5][4][n];
            coeffs_vert[5][4][i] = 0.0;
            graph[4][j][i] += graph[4][j][n] * alpha;
        }
        coeffs_top[4][n - 1] = coeffs_vert[5][4][n - 1];
        for (usize i = n; i < num_points; --i) {
            const double alpha = -coeffs_vert[5][3][i] / coeffs_vert[5][4][n];
            coeffs_vert[5][3][i] = 0.0;
            graph[3][j][i] += graph[4][j][n] * alpha;
        }
        coeffs_horiz[2][4][n] = coeffs_vert[5][3][n];
        {
            const double alpha = -coeffs_vert[5][2][n] / coeffs_vert[5][4][n];
            coeffs_vert[5][2][n] = 0.0;
            graph[2][j][n] += graph[4][j][n] * alpha;
        }
        {
            const double alpha = -coeffs_vert[5][1][n] / coeffs_vert[5][4][n];
            coeffs_vert[5][1][n] = coeffs_horiz[1][4][n] = 0.0;
            graph[1][j][n] += graph[4][j][n] * alpha;
        }

        // vertical 4
        for (usize i = n - 1; i < num_points; --i) {
            const double alpha = -coeffs_vert[4][3][i] / coeffs_vert[4][3][n];
            coeffs_vert[4][3][i] = 0.0;
            graph[3][j][i] += graph[3][j][n] * alpha;
        }
        coeffs_top[3][n - 1] = coeffs_vert[4][3][n - 1];
        for (usize i = n; i < num_points; --i) {
            const double alpha = -coeffs_vert[4][2][i] / coeffs_vert[4][3][n];
            coeffs_vert[4][2][i] = 0.0;
            graph[2][j][i] += graph[3][j][n] * alpha;
        }
        {
            const double alpha = -coeffs_vert[4][0][n] / coeffs_vert[4][3][n];
            coeffs_vert[4][0][n] = coeffs_horiz[0][3][n] = 0.0;
            graph[0][j][n] += graph[3][j][n] * alpha;
        }

        // vertical 3
        for (usize i = n - 1; i < num_points; --i) {
            const double alpha = -coeffs_vert[3][2][i] / coeffs_vert[3][2][n];
            coeffs_vert[3][2][i] = 0.0;
            graph[2][j][i] += graph[2][j][n] * alpha;
        }
        coeffs_top[2][n - 1] = coeffs_vert[3][2][n - 1];
        {
            const double alpha = -coeffs_vert[3][1][n] / coeffs_vert[3][2][n];
            coeffs_vert[3][1][n] = coeffs_horiz[1][2][n] = 0.0;
            graph[1][j][n] += graph[2][j][n] * alpha;
        }
        {
            const double alpha = -coeffs_vert[3][0][n] / coeffs_vert[3][2][n];
            coeffs_vert[3][0][n] = coeffs_horiz[0][2][n] = 0.0;
            graph[0][j][n] += graph[2][j][n] * alpha;
        }

        // vertical 2
        {
            const double alpha = -coeffs_vert[2][1][n] / coeffs_vert[2][2][0];
            coeffs_vert[2][1][n] = coeffs_horiz[1][2][0] = coeffs_top[1][n] = 0.0;
            graph[1][j][n] += graph[2][j][0] * alpha;
        }
        {
            const double alpha = -coeffs_vert[2][0][n] / coeffs_vert[2][2][0];
            coeffs_vert[2][0][n] = coeffs_horiz[0][2][0] = 0.0;
            graph[0][j][n] += graph[2][j][0] * alpha;
        }

        // vertical 1
        for (usize i = n - 1; i > 0; --i) {
            const double alpha = -coeffs_vert[1][1][i] / coeffs_vert[1][1][n];
            coeffs_vert[1][1][i] = 0.0;
            graph[1][j][i] += graph[1][j][n] * alpha;
        }
        coeffs_top[1][n - 1] = coeffs_vert[1][1][n - 1];

        // vertical 0
        for (usize i = n - 1; i > 0; --i) {
            const double alpha = -coeffs_vert[0][0][i] / coeffs_vert[0][0][n];
            coeffs_vert[0][0][i] = 0.0;
            graph[0][j][i] += graph[0][j][n] * alpha;
        }
        coeffs_top[0][n - 1] = coeffs_vert[0][0][n - 1];
    }

    void solve_implicit()
    {
        for (usize j = 1; j < num_layers; ++j) {
            reset(j);
            bottom_elimination_forward(j);
            top_elimination_backward(j);
            horizontal_elimination(j);
            vertical_elimination_forward(j);
            vertical_elimination_backward(j);
            for (usize k = 0; k < num_edges; ++k) {
                for (usize i = 0; i < num_points; ++i) {
                    graph[k][j][i] /= coeffs_main[k][i];
                    coeffs_main[k][i] = 1.0;
                }
            }
        }
    }

    void solve_explicit()
    {
        for (usize j = 1; j < num_layers; ++j) {
            graph[0][j][0] = {0.0, 0.0,  0.0};
            graph[1][j][0] = {0.0, 0.0,  0.0};
            graph[5][j][n] = {0.0, 0.0,  0.0};
            graph[6][j][n] = {0.0, 0.0,  0.0};

            for (usize k = 0; k < num_edges; ++k)
                for (usize i = 1; i < num_points - 1; ++i)
                    graph[k][j][i] = time_step / step_x / step_x * (graph[k][j - 1][i - 1] - 2.0 * graph[k][j - 1][i] + graph[k][j - 1][i + 1]) + graph[k][j - 1][i];

            const MPoint value023 = (4.0 * graph[2][j][1] - graph[2][j][2] + 4.0 * graph[3][j][1] - graph[3][j][2] - graph[0][j][n - 2] + 4.0 * graph[0][j][n - 1]) / 9.0;
            graph[0][j][n] = value023;
            graph[2][j][0] = value023;
            graph[3][j][0] = value023;
            const MPoint value124 = (4.0 * graph[4][j][1] - graph[4][j][2] - graph[1][j][n - 2] + 4.0 * graph[1][j][n - 1] - graph[2][j][n - 2] + 4.0 * graph[2][j][n - 1]) / 9.0;
            graph[1][j][n] = value124;
            graph[2][j][n] = value124;
            graph[4][j][0] = value124;
            const MPoint value3456 = (4.0 * graph[5][j][1] - graph[5][j][2] + 4.0 * graph[6][j][1] - graph[6][j][2] - graph[3][j][n - 2] + 4.0 * graph[3][j][n - 1] - graph[4][j][n - 2] + 4.0 * graph[4][j][n - 1]) / 12.0;
            graph[3][j][n] = value3456;
            graph[4][j][n] = value3456;
            graph[5][j][0] = value3456;
            graph[6][j][0] = value3456;
        }
    }
};


int main(const int argc, const char *const argv[])
{
    Matrix matrix_explicit(10, 200, 0.005);
    matrix_explicit.solve_explicit();
    Matrix matrix_implicit(10, 200, 0.005);
    matrix_implicit.solve_implicit();

    // for (usize N = 6; N <= 30; N += 6) {
    //     Matrix matrix1(N, 20, 0.0005);
    //     matrix1.solve_implicit();
    //     Matrix matrix2(2 * N, 20, 0.0005);
    //     matrix2.solve_implicit();
    //     for (usize i = 0; i < N; ++i) {
    //         std::cout << std::abs(matrix1.graph[4][1][i].z - matrix2.graph[4][1][2 * i].z) / 3.0 << " ";
    //     }
    //     std::cout << std::endl;
    // }

    // constexpr double taus[] = {0.005, 0.002, 0.001, 0.0005, 0.0002};

    // for (size_t i = 0; i < sizeof(taus) / sizeof(taus[0]); ++i) {
    //     Matrix matrix1(10, 5, taus[i]);
    //     matrix1.solve_implicit();
    //     Matrix matrix2(10, 10, taus[i] / 2.0);
    //     // std::cout << "x1=" << 4 * taus[i] << ", x2=" << 8 * taus[i] / 2.0 << std::endl;
    //     matrix2.solve_implicit();
    //     for (usize i = 0; i < matrix1.num_points; ++i) {
    //         std::cout << std::abs(matrix1.graph[4][4][i].z - matrix2.graph[4][8][i].z) / 3.0 << " ";
    //     }
    //     std::cout << std::endl;
    // }

    // Matrix matrix_explicit(20, 200, 0.0002);
    // matrix_explicit.solve_explicit();

    // std::cout << "Layer 0" << std::endl;
    // for (usize k = 0; k < NUM_EDGES; ++k) {
    //     for (usize i = 0; i < NUM_POINTS; ++i) {
    //         std::cout << graph[k][0][i] << " ";
    //     }
    // }
    // std::cout << std::endl;

    if (glfwInit() != GLFW_TRUE) {
        const char *description;
        glfwGetError(&description);
        throw std::runtime_error(std::format("glfwInit(): {}", description));
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    GLFWwindow *const window = glfwCreateWindow(1024, 900, "Heateq (GUI)", NULL, NULL);
    if (window == nullptr) {
        const char *description;
        glfwGetError(&description);
        throw std::runtime_error(
            std::format("glfwCreateWindow(): {}", description));
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    const GLenum error_code = glewInit();
    if (error_code != GLEW_OK) {
        const GLubyte *const description = glewGetErrorString(error_code);
        throw std::runtime_error(std::format(
            "glewInit(): {}", reinterpret_cast<const char *>(description)));
    }

    ImGui::CreateContext();
    ImPlot3D::CreateContext();

    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;

    ImFontConfig font_config;
    font_config.FontDataOwnedByAtlas = false;
    ImFont *font = io.Fonts->AddFontFromMemoryTTF(reinterpret_cast<void *>(gui_font_data),
        sizeof(gui_font_data), 14.0, &font_config);

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 100");

    static int current_layer = 0;
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::Begin("##window");
        if (ImPlot3D::BeginPlot("##plot", {-1.0, -1.0})) {
            for (usize k = 0; k < matrix_explicit.num_edges; ++k) {
                ImPlot3DSpec spec;
                spec.Offset = 0;
                spec.Stride = sizeof(MPoint);
                ImPlot3D::PlotLine("Яная схема", &matrix_explicit.graph_plane[k][0].x, &matrix_explicit.graph_plane[k][0].y,
                    &matrix_explicit.graph[k][current_layer][0].z, matrix_explicit.num_points, spec);
            }
            for (usize k = 0; k < matrix_explicit.num_edges; ++k) {
                ImPlot3DSpec spec;
                spec.Offset = 0;
                spec.Stride = sizeof(MPoint);
                ImPlot3D::PlotLine("Неявная схема", &matrix_implicit.graph_plane[k][0].x, &matrix_implicit.graph_plane[k][0].y,
                    &matrix_implicit.graph[k][current_layer][0].z, matrix_implicit.num_points, spec);
            }
            ImPlot3D::EndPlot();
        }
        ImGui::SliderInt("Слой", &current_layer, 0, matrix_explicit.num_layers - 1);
        ImGui::End();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImPlot3D::DestroyContext();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;
}