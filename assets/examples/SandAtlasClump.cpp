// Drop a Sand Atlas sphere clump onto a flat wall in MercuryDPM.
#include "Mercury3D.h"
#include "Particles/ClumpParticle.h"
#include "Species/LinearViscoelasticSpecies.h"
#include "Walls/InfiniteWall.h"
#include "../ClumpHeaders/Mercury3DClump.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
constexpr double micrometresToMetres = 1e-6;
constexpr double density = 1100.0; // kg/m³, an example material setting

struct Pebble
{
    Vec3D centre;
    double radius;
};

std::vector<Pebble> readPebbles(const char* filename)
{
    std::ifstream csv(filename);
    std::string row;
    if (!std::getline(csv, row) || row.find("radius (microns)") == std::string::npos)
        throw std::runtime_error("Expected a Sand Atlas clump CSV in micrometres.");

    std::vector<Pebble> pebbles;
    while (std::getline(csv, row))
    {
        if (row.find_first_not_of(" \t\r") == std::string::npos)
            continue;

        std::istringstream fields(row);
        double x, y, z, radius;
        char comma1, comma2, comma3;
        if (!(fields >> x >> comma1 >> y >> comma2 >> z >> comma3 >> radius)
            || comma1 != ',' || comma2 != ',' || comma3 != ','
            || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)
            || !std::isfinite(radius) || radius <= 0 || !(fields >> std::ws).eof())
            throw std::runtime_error("Expected four finite CSV columns with a positive radius.");

        pebbles.push_back({micrometresToMetres * Vec3D(x, y, z), micrometresToMetres * radius});
    }
    if (pebbles.empty())
        throw std::runtime_error("The clump CSV contains no spheres.");
    return pebbles;
}

struct MassProperties
{
    double mass;
    Vec3D centre;
    MatrixSymmetric3D inertia;
};

MassProperties estimateMassProperties(const std::vector<Pebble>& pebbles)
{
    Vec3D lower = pebbles.front().centre;
    Vec3D upper = lower;
    for (const auto& pebble : pebbles)
    {
        lower.X = std::min(lower.X, pebble.centre.X - pebble.radius);
        lower.Y = std::min(lower.Y, pebble.centre.Y - pebble.radius);
        lower.Z = std::min(lower.Z, pebble.centre.Z - pebble.radius);
        upper.X = std::max(upper.X, pebble.centre.X + pebble.radius);
        upper.Y = std::max(upper.Y, pebble.centre.Y + pebble.radius);
        upper.Z = std::max(upper.Z, pebble.centre.Z + pebble.radius);
    }

    // Midpoint integration over the union counts each overlap only once.
    const Vec3D span = upper - lower;
    const double step = std::max({span.X, span.Y, span.Z}) / 96;
    const auto cells = [step](double length) { return static_cast<int>(std::ceil(length / step)); };
    const int nx = cells(span.X), ny = cells(span.Y), nz = cells(span.Z);
    const Vec3D reference = 0.5 * (lower + upper);
    Vec3D sum(0, 0, 0);
    double xx = 0, xy = 0, xz = 0, yy = 0, yz = 0, zz = 0;
    unsigned int occupied = 0;

    for (int i = 0; i < nx; ++i)
        for (int j = 0; j < ny; ++j)
            for (int k = 0; k < nz; ++k)
            {
                const Vec3D point = lower + step * Vec3D(i + 0.5, j + 0.5, k + 0.5);
                const bool inside = std::any_of(pebbles.begin(), pebbles.end(), [&](const Pebble& pebble)
                {
                    return (point - pebble.centre).getLengthSquared() < pebble.radius * pebble.radius;
                });
                if (!inside)
                    continue;

                const Vec3D r = point - reference;
                ++occupied;
                sum += r;
                xx += r.X * r.X;
                xy += r.X * r.Y;
                xz += r.X * r.Z;
                yy += r.Y * r.Y;
                yz += r.Y * r.Z;
                zz += r.Z * r.Z;
            }

    if (!occupied)
        throw std::runtime_error("The clump is unresolved on the mass integration grid.");

    const Vec3D mean = sum / occupied;
    const double cellMass = density * step * step * step;
    const double mass = occupied * cellMass;
    // Include each cell's own moment of inertia about its centre.
    const double cellInertia = mass * step * step / 6;
    xx = cellMass * (xx - occupied * mean.X * mean.X);
    xy = cellMass * (xy - occupied * mean.X * mean.Y);
    xz = cellMass * (xz - occupied * mean.X * mean.Z);
    yy = cellMass * (yy - occupied * mean.Y * mean.Y);
    yz = cellMass * (yz - occupied * mean.Y * mean.Z);
    zz = cellMass * (zz - occupied * mean.Z * mean.Z);

    return {mass, reference + mean,
            MatrixSymmetric3D(yy + zz + cellInertia, -xy, -xz,
                              xx + zz + cellInertia, -yz, xx + yy + cellInertia)};
}

class ClumpDrop : public Mercury3Dclump
{
public:
    explicit ClumpDrop(const std::vector<Pebble>& pebbles)
        : pebbles_(pebbles), properties_(estimateMassProperties(pebbles))
    {
        setName("SandAtlasClump");
        setGravity({0, 0, -9.81});
        setMin({-0.01, -0.01, -0.001});
        setMax({0.01, 0.01, 0.01});
        setTimeMax(0.025);
        setSaveCount(50);

        auto* species = speciesHandler.copyAndAddObject(LinearViscoelasticSpecies());
        species->setDensity(density);
        species->setStiffness(200);
        species->setDissipation(0.002);
        setTimeStep(species->getCollisionTime(properties_.mass) / 50);
    }

    void setupInitialConditions() override
    {
        auto* species = speciesHandler.getObject(0);
        InfiniteWall floor;
        floor.setSpecies(species);
        floor.set({0, 0, -1}, {0, 0, 0});
        wallHandler.copyAndAddObject(floor);

        ClumpParticle body;
        body.setSpecies(species);
        body.setClump();
        body.setClumpMass(properties_.mass);
        body.setInitInertia(properties_.inertia);

        double radius = 0;
        double bottom = 0;
        for (const auto& pebble : pebbles_)
        {
            const Vec3D offset = pebble.centre - properties_.centre;
            body.addPebble(offset, pebble.radius);
            radius = std::max(radius, pebble.radius);
            bottom = std::min(bottom, offset.Z - pebble.radius);
        }
        body.setRadius(radius);
        body.setPosition({0, 0, 0.0004 - bottom});
        body_ = particleHandler.copyAndAddObject(body);
        if (particleHandler.getNumberOfObjects() != pebbles_.size() + 1)
            throw std::runtime_error("MercuryDPM did not create all the clump's pebbles.");
    }

    void actionsAfterTimeStep() override
    {
        contactedFloor_ = contactedFloor_ || interactionHandler.getNumberOfObjects() > 0;
        rebounded_ = rebounded_ || (contactedFloor_ && body_->getVelocity().Z > 0);
    }

    void report() const
    {
        if (!rebounded_ || !std::isfinite(body_->getPosition().Z))
            throw std::runtime_error("The clump did not rebound from the floor.");
        std::cout << "Sand Atlas clump: " << pebbles_.size() << " spheres, "
                  << properties_.mass << " kg; floor contact and rebound verified.\n";
    }

private:
    const std::vector<Pebble>& pebbles_;
    const MassProperties properties_;
    ClumpParticle* body_ = nullptr;
    bool contactedFloor_ = false;
    bool rebounded_ = false;
};
}

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "Usage: SandAtlasClump path/to/clump.csv\n";
        return 1;
    }

    try
    {
        const auto pebbles = readPebbles(argv[1]);
        ClumpDrop example(pebbles);
        example.solve();
        example.report();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
