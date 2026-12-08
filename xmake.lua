-- Black Flash — SKSE plugin for Skyrim SE/AE (CommonLibSSE-NG)
set_xmakever("2.8.2")

-- CommonLibSSE-NG as a submodule in lib/commonlibsse-ng
includes("lib/commonlibsse-ng")

set_project("BlackFlash")
set_version("0.1.2")
set_license("GPL-3.0")

set_languages("c++23")
set_warnings("allextra")
set_encodings("utf-8")

add_rules("mode.debug", "mode.releasedbg")
set_defaultmode("releasedbg")

-- debug tools (bDebugTiming/bDebugLog): local builds only
--   xmake f -m releasedbg --bf_debug=y -y && xmake -y
option("bf_debug")
    set_default(false)
    set_showmenu(true)
    set_description("Include the timing debug tools (bDebugTiming, bDebugLog)")
    add_defines("BF_DEBUG")
option_end()

target("BlackFlash")
    set_kind("shared")
    add_deps("commonlibsse-ng")
    add_options("bf_debug")

    add_rules("commonlibsse-ng.plugin", {
        name = "BlackFlash",
        author = "Magnus",
        description = "Black Flash (Jujutsu Kaisen) for Skyrim: a perfectly timed hit = 4x damage + freeze"
    })

    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src")
    set_pcxxheader("src/PCH.h")

    -- copy the DLL and PDB to dist/ after building
    after_build(function(target)
        local outdir = path.join(os.projectdir(), "dist", "SKSE", "Plugins")
        os.mkdir(outdir)
        os.cp(target:targetfile(), outdir)
        local pdb = target:symbolfile()
        if pdb and os.isfile(pdb) then
            os.cp(pdb, outdir)
        end
    end)
