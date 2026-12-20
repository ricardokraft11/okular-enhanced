# Image crop and rotation (protocol v1)

`image` accepts optional `imageCrop: [left, top, right, bottom]` (default
`[0,0,1,1]`) and `rotation` (clockwise degrees, multiples of 90).
Crop coordinates describe the source image **before** rotation. `rect` is the
final visible destination in normalized visual page coordinates. Clipping does
not delete hidden pixels or provide redaction. Inserted alpha becomes an `/SMask`.

`editOriginalImage` uses the same crop/rotation/destination fields plus `page`,
`streamOperationIndex`, `imageName`, and `oldRect` from inspection. It transforms
one `Do` invocation in place, preserves the image resource and masks, and does not
resample or rasterize the page. The helper rejects stale targets, invalid crops,
non-quarter turns, and external clipping paths before replacing the output file.
Images inside Form XObjects remain outside this inspector's scope.

The helper brackets its own rectangular clip and CTM with an
`/OkularImageEdit << /BBox [x y width height] >> BDC ... EMC` marked-content
sequence. `/BBox` is in PDF page coordinates. Inspection uses this visible box;
a later edit recognizes and replaces the exact wrapper, avoiding accumulated
clips and allowing save/reopen/edit cycles. Unknown wrappers are not unwrapped.
`q/Q` scopes preserve the invocation's inherited graphics state and z-order.

UI crop selects a rectangle in the currently displayed, already-rotated image.
The model maps it back through the quarter turn and composes it with the previous
source crop. The destination shrinks to the selected area without stretching.
A 90-degree turn swaps physical dimensions around the center; if necessary, the
image is uniformly reduced and translated to fit the page. Each action is one
undo operation. Multiple selection disables these actions.

After applying imported-object edits, the session adopts the saved PDF as a new
baseline and reimports its objects. The old undo stack and overlay session are
committed together, preventing stale content-stream indexes or loss of an earlier
save. An overlay-only save retains the existing editable-overlay workflow.

Validation: `python tools/test_okular_pdf_images.py` compares output with
independent ReportLab/Pillow references, verifies content integrity/searchable
text and untouched pages, page/view rotation and CropBox mapping, repeated edits,
shared image resources, alpha, resource-name collisions and atomic refusal.
Reproducible demonstration PDFs: `python tools/generate_image_edit_fixtures.py`.
