-- Black Flash — plugin SKSE para Skyrim SE/AE (CommonLibSSE-NG)
set_xmakever("2.8.2")

-- CommonLibSSE-NG como submódulo em lib/commonlibsse-ng
includes("lib/commonlibsse-ng")

set_project("BlackFlash")
set_version("0.1.0")
set_license("GPL-3.0")

set_languages("c++23")
set_warnings("allextra")
set_encodings("utf-8")

add_rules("mode.debug", "mode.releasedbg")
set_defaultmode("releasedbg")

-- ferramentas de debug (bDebugTiming/bDebugLog): só para builds locais
--   xmake f -m releasedbg --bf_debug=y -y && xmake -y
option("bf_debug")
    set_default(false)
    set_showmenu(true)
    set_description("Inclui as ferramentas de debug de timing (bDebugTiming, bDebugLog)")
    add_defines("BF_DEBUG")
option_end()

target("BlackFlash")
    set_kind("shared")
    add_deps("commonlibsse-ng")
    add_options("bf_debug")

    add_rules("commonlibsse-ng.plugin", {
        name = "BlackFlash",
        author = "Magnus",
        description = "Black Flash (Jujutsu Kaisen) para Skyrim: golpe no timing perfeito = 4x dano + congelamento"
    })

    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src")
    set_pcxxheader("src/PCH.h")

    -- copia a DLL e o .ini para dist/ depois de compilar
    after_build(function(target)
        local outdir = path.join(os.projectdir(), "dist", "SKSE", "Plugins")
        os.mkdir(outdir)
        os.cp(target:targetfile(), outdir)
        local pdb = target:symbolfile()
        if pdb and os.isfile(pdb) then
            os.cp(pdb, outdir)
        end
    end)
