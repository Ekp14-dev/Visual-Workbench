# Vendored Eclipse API headers

These are the public, header-only Eclipse Menu API headers from **Eclipse Menu v1.9.4**, copied from `include/*.hpp` at the upstream tag:

- Source: <https://git.eclipse.menu/EclipseMenu/EclipseMenu/tree/v1.9.4/include>
- Upstream API metadata: `api.include: ["include/*.hpp"]`
- License: Eclipse Public License 2.0; see `LICENSE.md` in this directory.

They are kept here so the mod can compile even when Geode CLI does not stage the dependency headers under `build/geode-deps`. The runtime dependency remains declared in the root `mod.json`; these local copies are only a compile-time fallback. If the Eclipse API version is upgraded, refresh these headers and re-test the integration.
