	.arm
	.global arm7BlockTable, arm9BlockTable, twl9BlockTable

.align 16
arm7BlockTable:
	.incbin "../binaries/arm7BlockTable.bin"

.align 16
arm9BlockTable:
	.incbin "../binaries/arm9BlockTable.bin"
	
.align 16
twl9BlockTable:
	.incbin "../binaries/twl9BlockTable.bin"