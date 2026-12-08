---
layout: page
title: Using The Sand Atlas in DEM
image: assets/images/dem-guide-photo.webp
tile_photo: true
description: Worked examples for YADE, MercuryDPM, LIGGGHTS and LAMMPS
permalink: /dem/
nav-menu: true
---

Choose a dataset from [The Sand Atlas]({{ '/all_sands.html' | relative_url }}). Use the `Particle ID` column in its properties summary when you download individual grains. Mesh coordinates, sphere centres and radii, and level-set grid spacing and distances use micrometres (µm). Multiply lengths by `1e-6` when your simulation uses metres.

## Contents
{:.no_toc}

* Table of contents
{:toc}

## YADE

Install the [Python package for The Sand Atlas](https://pypi.org/project/sand-atlas/) with `pip install "sand-atlas>=1.4.1"`. Run the downloads in that Python environment, then start YADE in the same directory.

### Surface meshes and sphere clumps

Download two Hostun meshes and one Couscous sphere clump.

```python
from sand_atlas import data

data.get_by_ids("hostun-0000005", 3, [1, 2])
data.get_clump("couscous-0000003", 1, 1)
```

At the YADE prompt, load the STL files and create a clump from the sphere coordinates and radii. The shifts place the three particles side by side.

```python
import numpy as np
from yade import utils, ymport

um_to_m = 1e-6
for i, particle_id in enumerate([1, 2]):
    O.bodies.append(ymport.stl(
        f"hostun-0000005_3_{particle_id}.stl",
        scale=um_to_m, shift=(i * 0.001, 0, 0), wire=False,
    ))

spheres = np.loadtxt(
    "couscous-0000003_clump_1_1.csv",
    delimiter=",", skiprows=1, ndmin=2,
) * um_to_m
O.bodies.appendClumped([
    utils.sphere((x + 0.003, y, z), r) for x, y, z, r in spheres
])
```

### Level-set particles

The [Hostun dataset]({{ '/sands/hostun-0000005/' | relative_url }}) provides signed-distance fields with their grid spacing. The YADE grids are downsampled and aligned with the grain’s principal inertia axes. The OpenVDB download retains the original resolution. Download one YADE particle with the Python package.

```python
from sand_atlas import data

data.get_level_set("hostun-0000005", "yade", 1)
```

Run this at the YADE prompt in a build with `ENABLE_LS_DEM=ON`. The example places the level-set particle at 4 mm on the x-axis.

```python
import numpy as np
from yade import utils
from yade.wrapper import RegularGrid

grain = np.load("hostun-0000005_level_set_1.npy", allow_pickle=False)
spacing = grain["spacing_um"].item() * 1e-6
distance = grain["distance_um"] * 1e-6
grid = RegularGrid(
    min=tuple(grain["origin_um"] * 1e-6),
    nGP=distance.shape, spacing=spacing,
)
O.bodies.append(utils.levelSetBody(
    grid=grid, distField=distance.tolist(), center=(0.004, 0, 0),
    smearCoeff=2, nodesPath=1,
))
```

[YADE level-set documentation](https://yade-dev.gitlab.io/trunk/yade.utils.html#yade.utils.levelSetBody)

## MercuryDPM

This example drops a Couscous grain onto a flat wall using MercuryDPM’s rigid sphere clumps. The driver converts the CSV coordinates and radii to metres and estimates the centre of mass and inertia from the union of the spheres, counting overlaps once. The contact parameters and density are demonstration settings.

Download one grain with the [Python package for The Sand Atlas](https://pypi.org/project/sand-atlas/).

```python
from sand_atlas import data

data.get_clump("couscous-0000003", 1, 1)
```

From the directory containing the CSV and your `MercurySource` checkout, download the [C++ driver]({{ '/assets/examples/SandAtlasClump.cpp' | relative_url }}) and build it. The example was tested with MercuryDPM developer revision `56da5ed`. See the [MercuryDPM installation instructions](https://www.mercurydpm.org/downloads/developers-version) for compiler and CMake setup.

```sh
curl -fL https://sand-atlas.scigem.com/assets/examples/SandAtlasClump.cpp \
  -o MercurySource/Drivers/Clump/Single/SandAtlasClump.cpp
cmake -S MercurySource -B MercuryBuild
cmake --build MercuryBuild --target SandAtlasClump --parallel 4
./MercuryBuild/Drivers/Clump/Single/SandAtlasClump couscous-0000003_clump_1_1.csv
```

The driver writes the usual MercuryDPM output files with the prefix `SandAtlasClump`. A successful run prints `floor contact and rebound verified` and reports nine spheres for this grain.

## LIGGGHTS

This example drops the same nine-sphere [Couscous grain]({{ '/sands/couscous-0000003/' | relative_url }}) used in the MercuryDPM example. LIGGGHTS computes the clump’s mass and inertia from the union of the spheres. The density and contact properties are demonstration settings. The example was tested with [LIGGGHTS-PUBLIC 3.8.0 on Debian](https://packages.debian.org/trixie/liggghts).

Download the grain with the Python package for The Sand Atlas and write a whitespace-separated template. The coordinates and radii stay in micrometres in this file. The LIGGGHTS input converts them to metres when loading it.

```python
import csv
from pathlib import Path

from sand_atlas import data

clump = data.get_clump("couscous-0000003", 1, 1)
with clump.open(newline="") as source:
    rows = csv.reader(source)
    next(rows)
    spheres = [" ".join(row) for row in rows]

Path("couscous.multisphere").write_text("\n".join(spheres) + "\n", encoding="ascii")
```

Download the [LIGGGHTS input file]({{ '/assets/examples/SandAtlasClump.liggghts' | relative_url }}) and run it in the same directory.

```sh
curl -fLO https://sand-atlas.scigem.com/assets/examples/SandAtlasClump.liggghts
liggghts -in SandAtlasClump.liggghts
```

The run inserts one clump with nine spheres. In `couscous-clump.dump`, the three columns after each `ITEM: ENTRIES` header give the centre-of-mass height, vertical velocity, and vertical force in SI units. The first upward contact force was sampled at 12.09 ms. The vertical velocity changed from about −0.119 m/s before impact to +0.032 m/s after it. LIGGGHTS 3.8.0 prints a multisphere energy warning, so this example checks rebound from the body trajectory. The `couscous-pebbles.dump` file records the individual sphere positions and shared clump ID.

## LAMMPS

This example drops the same nine-sphere Couscous grain in LAMMPS. The preparation script integrates the union of the spheres on a grid to obtain the mass, centre of mass and inertia tensor in SI units. LAMMPS reads those properties with `fix rigid/nve … infile` and applies gravity using the corrected body mass. The contact settings are illustrative. The example was tested with LAMMPS 4 Feb 2025 with the `GRANULAR` and `RIGID` packages. [LAMMPS rigid-body documentation](https://docs.lammps.org/fix_rigid.html)

Download the clump with the Python package for The Sand Atlas.

```python
from sand_atlas import data

data.get_clump("couscous-0000003", 1, 1)
```

Download the [Python preparation script]({{ '/assets/examples/prepare_lammps_clump.py' | relative_url }}) and [LAMMPS input]({{ '/assets/examples/SandAtlasClump.lammps' | relative_url }}) to the same directory. Run the preparation script with NumPy installed in your Python environment, then run LAMMPS.

```sh
curl -fLO https://sand-atlas.scigem.com/assets/examples/prepare_lammps_clump.py
curl -fLO https://sand-atlas.scigem.com/assets/examples/SandAtlasClump.lammps
python prepare_lammps_clump.py couscous-0000003_clump_1_1.csv
lmp -in SandAtlasClump.lammps
```

The preparation script writes `couscous.data` for the spheres and `couscous.rigid` for the integrated rigid body. The body trajectory in `couscous-lammps-body.dat` records timestep, centre-of-mass height, vertical velocity and vertical force. In the tested drop, the first upward force was sampled at 9.04 ms and the centre-of-mass velocity changed from −0.089 m/s before impact to +0.035 m/s on rebound. `couscous-lammps-pebbles.dump` records the nine sphere positions and radii.
