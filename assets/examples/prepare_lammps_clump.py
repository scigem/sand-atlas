"""Write the sphere geometry and overlap-corrected rigid-body data for LAMMPS."""

import argparse
import csv
from pathlib import Path

import numpy as np

DENSITY = 1100.0  # kg/m³
RELEASE_GAP = 0.0004  # m above the floor
CELLS_ACROSS = 256


def sphere_union(centres, radii, cells_across=CELLS_ACROSS):
    """Return the mass, centre of mass, and inertia about that centre in SI units."""
    lower = (centres - radii[:, None]).min(axis=0)
    span = (centres + radii[:, None]).max(axis=0) - lower
    step = span.max() / cells_across
    axes = [(np.arange(int(np.ceil(length / step))) + 0.5) * step for length in span]
    x, y, z = axes
    count = 0
    first = np.zeros(3)
    second = np.zeros((3, 3))

    # Sample the union at cell centres. A cell covered by several spheres is counted once.
    local = centres - lower
    for coordinate in x:
        occupied = np.zeros((len(y), len(z)), dtype=bool)
        for (cx, cy, cz), radius in zip(local, radii):
            cross_section = radius**2 - (coordinate - cx)**2
            if cross_section > 0:
                occupied |= ((y[:, None] - cy)**2 + (z[None, :] - cz)**2) < cross_section
        iy, iz = np.nonzero(occupied)
        points = np.column_stack((np.full(len(iy), coordinate), y[iy], z[iz]))
        count += len(points)
        first += points.sum(axis=0)
        second += points.T @ points

    if count == 0:
        raise ValueError("The clump is unresolved on the integration grid.")

    mean = first / count
    centred = second - count * np.outer(mean, mean)
    cell_mass = DENSITY * step**3
    mass = count * cell_mass
    inertia = cell_mass * (np.trace(centred) * np.eye(3) - centred)
    inertia += (mass * step**2 / 6) * np.eye(3)  # inertia of the cells about their own centres
    return mass, mean + lower, inertia


def prepare(csv_file):
    with csv_file.open(newline="") as stream:
        rows = csv.reader(stream)
        header = next(rows, [])
        if header != ["x (microns)", "y (microns)", "z (microns)", "radius (microns)"]:
            raise ValueError("Expected a Sand Atlas clump CSV in micrometres.")
        spheres = np.array([list(map(float, row)) for row in rows]) * 1e-6
    if spheres.shape != (9, 4) or not np.all(np.isfinite(spheres)) or np.any(spheres[:, 3] <= 0):
        raise ValueError("Expected nine rows of finite coordinates and positive radii.")

    centres, radii = spheres[:, :3], spheres[:, 3]
    mass, centre, inertia = sphere_union(centres, radii)
    positions = centres - centre
    centre_height = RELEASE_GAP - (positions[:, 2] - radii).min()
    positions[:, 2] += centre_height
    bounds = [(-0.004, 0.004), (-0.004, 0.004), (-0.001, 0.006)]
    if any(np.any(positions[:, axis] - radii <= lo) or np.any(positions[:, axis] + radii >= hi)
           for axis, (lo, hi) in enumerate(bounds)):
        raise ValueError("The clump does not fit in the simulation box.")

    with Path("couscous.data").open("w", encoding="ascii") as data:
        data.write("Sand Atlas Couscous grain in SI units\n\n9 atoms\n1 atom types\n\n")
        for (lo, hi), axis in zip(bounds, "xyz"):
            data.write(f"{lo} {hi} {axis}lo {axis}hi\n")
        data.write("\nAtoms # sphere\n\n")
        for i, (position, radius) in enumerate(zip(positions, radii), start=1):
            x, y, z = position
            data.write(f"{i} 1 {2 * radius:.16g} {DENSITY:.16g} {x:.16g} {y:.16g} {z:.16g}\n")

    # The single rigid body has ID 1. Tensor components are in the simulation axes.
    moments = (inertia[0, 0], inertia[1, 1], inertia[2, 2], inertia[0, 1], inertia[0, 2], inertia[1, 2])
    values = " ".join(f"{value:.16g}" for value in (mass, 0, 0, centre_height, *moments))
    Path("couscous.rigid").write_text(f"1\n1 {values} 0 0 0 0 0 0 0 0 0\n", encoding="ascii")
    print(f"Union mass: {mass:.8g} kg. Wrote couscous.data and couscous.rigid.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    prepare(parser.parse_args().csv)
