# CompG-AlgoAutumn

C/C++ computer graphics coursework: hidden-line removal for curved surfaces.

The target scene is a Utah teapot represented by Bézier patches. The renderer
will distinguish visible silhouettes, patch boundaries, and user-adjustable
isoparametric curves. Geometric visibility, rather than a z-buffer-only
shortcut, is the intended implementation direction.

This repository currently contains project setup only. No renderer or build
system has been implemented yet. Upstream reference checkouts are kept locally
in the ignored `refer-s/` directory for study, not as submitted work.

Any later reuse must preserve upstream licensing and attribution. AI-assisted
work and the student's own implementation must be disclosed in the final report.
