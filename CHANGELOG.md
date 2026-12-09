# Changelog

Here we document changes that affect the public API or changes that need to be communicated to
other developers.

The changelog consists of one markdown file per change in [docs/changelog](docs/changelog), named
`YYYY-MM-DD-short-title.md`, for example `2026-11-30-hdf5-direct-chunk-reading.md`. Keeping each
entry in its own file avoids merge conflicts when several pull requests add entries at the same
time. The entries are shown, newest first, on the Get Started page of the Inviwo application.

## Adding an entry

Create a new file in `docs/changelog/` with the current date and a short, descriptive title as the
file name. The file starts with a level one heading holding the title, followed by one or more
paragraphs describing the change:

```markdown
# Short descriptive title

One or more paragraphs describing the change. Name the affected classes, functions, modules, and
headers. For breaking changes add a short migration guide, optionally with code examples.
```

Use `###` for subsections (e.g. `### Migration guide`) and fenced code blocks for code examples.
Images go in `docs/changelog/images/` and are referenced relative to the entry file, e.g.
`![Caption](images/my-feature.jpg)`.

The entries are embedded into the application as Qt resources at build time, so after adding one
you need to re-run CMake for it to be included in a build that does not have access to the source
tree.
