OPTION _EXPLICIT
$CONSOLE:ONLY
CHDIR _STARTDIR$

' The BMP references use FFmpeg's VP8 planes with bilinear chroma upsampling and BT.601 conversion.
CONST TEST_IMAGE_FORMAT = "bmp"
CONST TEST_IMAGE_01 = "1"
CONST TEST_IMAGE_02 = "2"
CONST TEST_IMAGE_03 = "3"
CONST TEST_IMAGE_04 = "4"
CONST TEST_IMAGE_05 = "5"
CONST TOLERANCE_LIMIT = 0

DoImageFile TEST_IMAGE_01
DoImageFile TEST_IMAGE_02
DoImageFile TEST_IMAGE_03
DoImageFile TEST_IMAGE_04
DoImageFile TEST_IMAGE_05
DoWebPSave

SYSTEM


SUB PrintImageDetails (handle AS LONG, testFileName AS STRING)
    _DEST handle

    DIM iWidth AS LONG: iWidth = _WIDTH(handle)
    DIM iHeight AS LONG: iHeight = _HEIGHT(handle)

    _DEST _CONSOLE

    DIM fullTestFileName AS STRING: fullTestFileName = testFileName + "." + TEST_IMAGE_FORMAT

    PRINT "Testing against "; fullTestFileName; " ("; iWidth; "x"; iHeight; ")."
    '_SAVEIMAGE testFileName, handle, TEST_IMAGE_FORMAT
    AssertImage2 handle, fullTestFileName, TOLERANCE_LIMIT

    PRINT
END SUB


SUB DoImageFile (testFileName AS STRING)
    DIM fileName AS STRING: fileName = testFileName + ".webp"

    PRINT "Loading image from storage "; fileName; " ... ";

    DIM h AS LONG: h = _LOADIMAGE(fileName, 32)

    IF h < -1 THEN
        PRINT "done."

        PrintImageDetails h, testFileName

        _FREEIMAGE h
    ELSE
        PRINT "failed!"
    END IF
END SUB

SUB DoWebPSave
    DIM stem AS STRING
    stem = COMMAND$(1)
    IF LEN(stem) THEN stem = stem + "/"
    stem = stem + "webp_save_test"

    DIM original AS LONG: original = _NEWIMAGE(3, 2, 32)
    DIM pixels AS _MEM: pixels = _MEMIMAGE(original)

    ' Include opaque, translucent, and fully transparent pixels with nonzero RGB.
    DIM i AS LONG
    FOR i = 0 TO 5
        _MEMPUT pixels, pixels.OFFSET + i * 4, _RGBA32(11 + i * 45, 37 + i * 33, 101 + i * 23, i * 51) AS _UNSIGNED LONG
    NEXT
    _MEMFREE pixels

    ' The extension takes precedence over a conflicting requirement.
    _SAVEIMAGE stem + ".WeBP", original, "PNG"
    CheckWebP stem + ".WeBP", original
    PRINT "PASS WebP extension"

    _SAVEIMAGE stem + "_format", original, "WEBP"
    CheckWebP stem + "_format.webp", original
    PRINT "PASS WEBP requirement"

    _FREEIMAGE original
END SUB

SUB CheckWebP (path AS STRING, original AS LONG)
    IF NOT _FILEEXISTS(path) THEN PRINT "Missing file "; path: SYSTEM 1

    DIM f AS LONG: f = FREEFILE
    OPEN path FOR BINARY ACCESS READ AS #f
    DIM encoded AS STRING: encoded = SPACE$(LOF(f))
    GET #f, , encoded
    CLOSE #f

    IF LEFT$(encoded, 4) <> "RIFF" OR MID$(encoded, 9, 8) <> "WEBPVP8L" THEN PRINT "Expected lossless WebP": SYSTEM 1

    DIM decoded AS LONG: decoded = _LOADIMAGE(path, 32)
    CheckPixels decoded, original
    _FREEIMAGE decoded

    decoded = _LOADIMAGE(encoded, 32, "MEMORY")
    CheckPixels decoded, original
    _FREEIMAGE decoded

    KILL path
END SUB

SUB CheckPixels (actual AS LONG, original AS LONG)
    IF actual >= -1 THEN PRINT "WebP decode failed": SYSTEM 1
    IF _WIDTH(actual) <> _WIDTH(original) OR _HEIGHT(actual) <> _HEIGHT(original) THEN PRINT "WebP dimensions changed": SYSTEM 1

    DIM src AS _MEM: src = _MEMIMAGE(original)
    DIM dst AS _MEM: dst = _MEMIMAGE(actual)
    DIM byteOffset AS _OFFSET
    FOR byteOffset = 0 TO src.SIZE - 4 STEP 4
        IF _MEMGET(src, src.OFFSET + byteOffset, _UNSIGNED LONG) <> _MEMGET(dst, dst.OFFSET + byteOffset, _UNSIGNED LONG) THEN
            PRINT "WebP pixel changed at byte "; byteOffset
            SYSTEM 1
        END IF
    NEXT
    _MEMFREE dst
    _MEMFREE src
END SUB


'$INCLUDE:'../utilities/imageassert.bm'
'$INCLUDE:'../utilities/base64.bm'
