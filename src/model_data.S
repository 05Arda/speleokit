/* Embeds the unmodified Walls geomagnetic model and SVG template. */
    .section .rodata
    .balign 16
    .globl walls_igrf_bin
walls_igrf_bin:
    .incbin "Walls32/res/igrf.bin"
    .data
    .globl walls_svg_template, walls_svg_template_end
walls_svg_template:
    .incbin "Walls32/wallsvg/res/wallsvg.xml"
walls_svg_template_end:
    .byte 0
    .section .note.GNU-stack,"",@progbits
