---
layout: page
title: Using Sand Atlas in DEM
permalink: /dem/
nav-menu: true
---

Choose a dataset from the [Sand Atlas catalogue]({{ '/all_sands.html' | relative_url }}). Use the `Particle ID` column in its properties summary when you download individual grains. Mesh coordinates, sphere centres and radii, and level-set grid spacing and distances use micrometres (µm). Multiply lengths by `1e-6` when your simulation uses metres.

## YADE

Install the [Sand Atlas Python package](https://pypi.org/project/sand-atlas/) with `pip install "sand-atlas>=1.4.1"`. Run the downloads in that Python environment, then start YADE in the same directory.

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
