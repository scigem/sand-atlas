// Translate a Sand Atlas STL as a prescribed boundary and check its contact with a sphere.
#include "Mercury3D.h"
#include "Species/LinearViscoelasticSpecies.h"
#include "Walls/TriangleWall.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
constexpr double micrometresToMetres = 1e-6;
constexpr double meshSpeed = 0.025; // m/s
constexpr double probeRadius = 50e-6;
constexpr double initialGap = 80e-6;

class MovingMesh : public Mercury3D
{
public:
    explicit MovingMesh(const std::string& filename) : filename_(filename)
    {
        if (filename_.size() < 4 || filename_.substr(filename_.size() - 4) != ".stl"
            || !std::ifstream(filename_, std::ios::binary))
            throw std::runtime_error("Supply a readable Sand Atlas binary STL file.");

        setName("SandAtlasMovingMesh");
        setGravity({0, 0, 0});
        setTimeMax(0.008);
        setSaveCount(400);

        auto* species = speciesHandler.copyAndAddObject(LinearViscoelasticSpecies());
        species->setDensity(2500); // kg/m³, for the probe sphere
        const double mass = (4.0 / 3) * constants::pi * std::pow(probeRadius, 3) * species->getDensity();
        species->setStiffnessAndRestitutionCoefficient(20, 0.7, mass);
        setTimeStep(species->getCollisionTime(mass) / 50);
    }

    void setupInitialConditions() override
    {
        auto* species = speciesHandler.getObject(0);
        wallHandler.readTriangleWall(filename_, species, micrometresToMetres,
                                     {0, 0, 0}, {0, 0, meshSpeed});
        if (wallHandler.getNumberOfObjects() == 0)
            throw std::runtime_error("The STL produced no triangles.");

        const auto* first = static_cast<const TriangleWall*>(wallHandler.getObject(0));
        Vec3D highest = first->getVertex(0);
        Vec3D lower = highest, upper = highest;
        for (const auto* wall : wallHandler)
            for (const auto& vertex : static_cast<const TriangleWall*>(wall)->getVertices())
            {
                if (vertex.Z > highest.Z)
                    highest = vertex;
                lower = {std::min(lower.X, vertex.X), std::min(lower.Y, vertex.Y),
                         std::min(lower.Z, vertex.Z)};
                upper = {std::max(upper.X, vertex.X), std::max(upper.Y, vertex.Y),
                         std::max(upper.Z, vertex.Z)};
            }

        const double margin = 5 * (probeRadius + initialGap + meshSpeed * getTimeMax());
        setMin(lower - Vec3D(margin, margin, margin));
        setMax(upper + Vec3D(margin, margin, margin));

        SphericalParticle probe;
        probe.setSpecies(species);
        probe.setRadius(probeRadius);
        probeStart_ = highest + Vec3D(0, 0, probeRadius + initialGap);
        probe.setPosition(probeStart_);
        probe_ = particleHandler.copyAndAddObject(probe);

        // The VTK time series shows the prescribed mesh and the responding particle.
        wallHandler.setWriteVTK(true);
        setParticlesWriteVTK(true);
    }

    void actionsAfterTimeStep() override
    {
        contacted_ = contacted_ || interactionHandler.getNumberOfObjects() > 0;
    }

    void report() const
    {
        // The STL importer sets each wall's initial position to the chosen origin.
        const double travel = wallHandler.getObject(0)->getPosition().Z;
        const double probeRise = probe_->getPosition().Z - probeStart_.Z;
        if (!contacted_ || !(probeRise > 0) || !std::isfinite(probeRise) || !std::isfinite(travel)
            || std::abs(travel - meshSpeed * getTimeMax()) > 2 * meshSpeed * getTimeStep())
            throw std::runtime_error("Expected the STL to translate, contact and lift the sphere.");

        std::cout << "Imported " << wallHandler.getNumberOfObjects()
                  << " STL triangles; mesh travelled " << travel * 1e6
                  << " µm and lifted the sphere " << probeRise * 1e6 << " µm.\n";
    }

private:
    const std::string filename_;
    Vec3D probeStart_;
    SphericalParticle* probe_ = nullptr;
    bool contacted_ = false;
};
}

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "Usage: SandAtlasMovingMesh path/to/particle.stl\n";
        return 1;
    }

    try
    {
        MovingMesh example(argv[1]);
        example.solve();
        example.report();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
