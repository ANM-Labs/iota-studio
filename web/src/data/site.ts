export const SITE = {
  name: 'Iota Studio',
  tagline: 'Cross-Platform Audio-Reactive Visualizer Studio',
  description:
    'Native C++20 studio, OpenGL 4.5 / GLES 3.0 / WebGL2 engine for designing, previewing, and exporting audio-reactive music visualizers on Windows, Linux, Android, and WebAssembly.',
  repoOwner: 'ANM-Labs',
  repoName: 'iota-studio',
  repoUrl: 'https://github.com/ANM-Labs/iota-studio',
  releasesUrl: 'https://github.com/ANM-Labs/iota-studio/releases',
  issuesUrl: 'https://github.com/ANM-Labs/iota-studio/issues',
  apiLatestUrl: 'https://api.github.com/repos/ANM-Labs/iota-studio/releases/latest',
  templatesCatalogUrl: 'https://vorlie.github.io/iota-studio-templates/index.json',
  templatesRepoUrl: 'https://github.com/ANM-Labs/iota-studio-templates',
  fallbackVersion: '2.8.0',
};

export interface NavItem {
  label: string;
  href: string;
  matchPrefix?: string;
}

export const NAV_ITEMS: NavItem[] = [
  { label: 'Home', href: '/' },
  { label: 'Features', href: '/features/' },
  { label: 'Web Studio', href: '/studio/' },
  { label: 'Templates', href: '/templates/' },
  { label: 'Download', href: '/download/' },
  { label: 'Docs', href: '/docs/', matchPrefix: '/docs/' },
  { label: 'Palette Manager', href: '/palette/' },
];

export interface DocsNavItem {
  title: string;
  href: string;
  summary: string;
  section: 'Start Here' | 'Core Reference' | 'Guides & Integrations' | 'Platform & Dev';
}

export const DOCS_NAV: DocsNavItem[] = [
  {
    title: 'Getting Started',
    href: '/docs/',
    summary: 'Overview, project formats (.iota / .viz / .json), portable audio paths, and workflow.',
    section: 'Start Here',
  },
  {
    title: 'Timeline & Keyframes',
    href: '/docs/timeline/',
    summary: 'Stopwatch animation, Dope Sheet multi-key editing, Separate Dimensions, and dual Value/Speed Graph Editor.',
    section: 'Start Here',
  },
  {
    title: 'Keyboard Shortcuts',
    href: '/docs/shortcuts/',
    summary: 'Complete Studio keyboard & mouse shortcuts for playback, timeline editing, layers, and Graph Editor.',
    section: 'Start Here',
  },
  {
    title: 'Elements & MVars',
    href: '/docs/elements/',
    summary: 'All 20 layer types (including Lyrics, ParticleForm, and Null rigging), SoundKeys bands, and all 26 MVar signal modes.',
    section: 'Core Reference',
  },
  {
    title: 'Lyrics & Text Tokens',
    href: '/docs/lyrics-and-text/',
    summary: 'Synced .lrc / ELRC / .lyricsfile.yaml lyrics with 8 animation presets, native Text Typewriter, dynamic tokens, and URIs.',
    section: 'Core Reference',
  },
  {
    title: 'Custom GLSL Shaders',
    href: '/docs/shaders/',
    summary: 'GLSL 450 uniforms, @param Inspector controls, canvas-below Post-FX, and OKLab / linear RGB color palettes.',
    section: 'Core Reference',
  },
  {
    title: 'Lua 5.4 Scripting',
    href: '/docs/scripting/',
    summary: 'Sandboxed Lua automation scripts, 6 starter macros, and per-frame on_frame(ctx) shader & text/lyric hooks.',
    section: 'Core Reference',
  },
  {
    title: 'Tutorials',
    href: '/docs/tutorials/',
    summary: 'Step-by-step guides: SoundKeys audio-reactive builds, karaoke lyrics, and Lua-driven orbital HUD shaders.',
    section: 'Guides & Integrations',
  },
  {
    title: 'MCP & Live Bridge',
    href: '/docs/mcp/',
    summary: 'Opt-in stdio MCP server (iota_mcp), Live Studio Bridge IPC, and safe working copies.',
    section: 'Guides & Integrations',
  },
  {
    title: 'Linux & Wayland',
    href: '/docs/linux/',
    summary: 'Distro packages, CMake presets, Wayland vblank pacing, VA-API export, and Arch PKGBUILD.',
    section: 'Platform & Dev',
  },
  {
    title: 'Building & Architecture',
    href: '/docs/building/',
    summary: 'System requirements, tech stack, module layout, Windows/Linux/Wasm builds, tests, and installers.',
    section: 'Platform & Dev',
  },
  {
    title: 'Contributing & Codebase',
    href: '/docs/contributing/',
    summary: 'Contributor workflow, module map, extension recipes (effects, shaders, templates), and CI checks.',
    section: 'Platform & Dev',
  },
];

export interface ElementInfo {
  name: string;
  category: 'Audio' | 'Visual' | 'Effect';
  summary: string;
}

export const ELEMENTS: ElementInfo[] = [
  { name: 'AudioProvider', category: 'Audio', summary: 'Waveform, kissfft Spectrum, or direct DFT Spectrum2 analyzer with AGC and IEC A-weighting.' },
  { name: 'SoundKeys', category: 'Audio', summary: 'Extracts 3 independent frequency/amplitude bands (R1, R2, R3) with interactive visual selection and falloff modes.' },
  { name: 'Bars', category: 'Visual', summary: 'Circle, HorizontalLine, SidedPolygon, or Letter shapes rendered as Bars, SharpBars, RoundBars, or spline-interpolated curves.' },
  { name: 'Particles', category: 'Visual', summary: 'Up to 50,000 3D GPU particles with 8 emitter shapes, curl turbulence, force fields, aux sub-particles, and DoF bokeh.' },
  { name: 'ParticleForm', category: 'Visual', summary: 'Up to 100,000+ GPU 3D form particles with Box/Sphere/OBJ mesh/ImagePlane grids, Curl/Radial/Attractor fields, and DoF bokeh.' },
  { name: 'Image', category: 'Visual', summary: 'Bundled or procedural textures with optional per-layer Gaussian/Kawase blur and HDR emissive gain.' },
  { name: 'Video', category: 'Visual', summary: 'FFmpeg libav* video playback with planar GPU YUV decoding, loop/trim modes, audio track import, and offline media fallback.' },
  { name: 'Shape', category: 'Visual', summary: 'Analytic 2D SDF vector shapes (Rectangle, Ellipse, Ring, Polygon, Star, Line) with gradients, aligned strokes, Trim Paths, and dashes.' },
  { name: 'Text', category: 'Visual', summary: 'Unicode-shaped typography with dynamic glyph atlas, circularly dilated outlines, drop shadows, live tokens, and native UTF-8 Typewriter Reveal & Cursor.' },
  { name: 'Lyrics', category: 'Visual', summary: 'Synced .lrc, Enhanced LRC (word karaoke), and .lyricsfile.yaml layer with 8 built-in presets, sub-pixel GPU karaoke sweep, dual-line translations, and beat pulse.' },
  { name: 'StatText', category: 'Visual', summary: 'Dynamic live telemetry and audio track readout overlay driven by text tokens.' },
  { name: 'AppLogo', category: 'Visual', summary: 'Stylized logo element with alpha/glow controls compatible with preset compositions.' },
  { name: 'Null', category: 'Visual', summary: 'Invisible transform controller layer for AE-style parent/child rigging hierarchies without rendering pixels.' },
  { name: 'CustomShader', category: 'Visual', summary: 'User GLSL 450 generator or Post-FX shader with live editing, TargetImage1..3 inputs, u_spectrumTex FFT, and u_prevFrame feedback.' },
  { name: 'BlurEffect', category: 'Effect', summary: 'Dual Kawase, Gaussian, Radial, and Directional GPU blur supporting composition:0 canvas-below capture.' },
  { name: 'RgbSplitEffect', category: 'Effect', summary: 'Audio-reactive per-channel chromatic aberration split across radial or directional offsets.' },
  { name: 'MotionBlurEffect', category: 'Effect', summary: 'IGN-jittered 4–64 sample shutter blur across translation, radial zoom, spin, and temporal persistence trails.' },
  { name: 'ShakeEffect', category: 'Effect', summary: '4-axis S_Shake-grade camera shake (X/Y/Z/Tilt) with fractal Perlin/Catmull noise, per-channel RGB split, and crop.' },
  { name: 'TwitchEffect', category: 'Effect', summary: 'SoundKeys-driven multi-operator glitch (Slide + RGB Split, Scale + Tilt, Light Strobe, Color, Blur, Glitch Slice).' },
  { name: 'MirrorEffect', category: 'Effect', summary: 'Horizontal, vertical, or quadrant symmetry mirroring over compositions or canvas-below layers.' },
];

export const MVAR_MODES: string[] = [
  'Nothing',
  'Constant',
  'IsPlaying',
  'Beat',
  'BeatCamShakeMore',
  'BeatCamShakeLess',
  'TotalTime',
  'TotalTimeBackward',
  'TotalTimeWhenPlaying',
  'ConstantShakeMore',
  'ConstantShake',
  'BeatRandomShake',
  'TrackPosition',
  'TotalTimeAndBeat',
  'ConstantShakeRotMore',
  'ConstantShakeRotLess',
  'BeatCamShakeRotMore',
  'BeatCamShakeRotLess',
  'PeakBarIndex',
  'BeatTriggerAnim',
  'SoundKeys1',
  'SoundKeys2',
  'SoundKeys3',
  'SoundKeysShake1',
  'SoundKeysShake2',
  'SoundKeysShake3',
];

export interface BuiltinShaderInfo {
  id: string;
  title: string;
  fileName: string;
  category: 'Audio-Reactive' | 'Procedural & Fluid' | 'Cinematic & Lens' | 'Geometric & Sci-Fi' | 'Retro & Artistic';
  kind: 'Post-FX' | 'Generator';
  paletteSpace: 'linear' | 'oklab' | 'none';
  description: string;
}

export const BUILTIN_SHADERS: BuiltinShaderInfo[] = [
  { id: 'bass_shockwave', title: 'Bass Shockwave', fileName: 'BassShockwave.glsl', category: 'Audio-Reactive', kind: 'Post-FX', paletteSpace: 'linear', description: 'Expanding radial bass shockwave ring with subtle chromatic fringe driven by SoundKeys bass and beat.' },
  { id: 'beat_glitch', title: 'Beat Glitch & Slice', fileName: 'BeatGlitch.glsl', category: 'Audio-Reactive', kind: 'Post-FX', paletteSpace: 'linear', description: 'Beat-triggered horizontal slice displacement and RGB tear above threshold.' },
  { id: 'audio_warp', title: '3-Band Audio Warp', fileName: 'AudioWarp.glsl', category: 'Audio-Reactive', kind: 'Post-FX', paletteSpace: 'none', description: 'Bass radial zoom, mid-band UV swirl, and high-band shimmer driven by u_soundKeys.' },
  { id: 'audio_nebula', title: 'Audio-Reactive Nebula', fileName: 'AudioNebula.glsl', category: 'Audio-Reactive', kind: 'Generator', paletteSpace: 'linear', description: 'Domain-warped FBM nebula clouds reactive to bass, mids, highs, and beat.' },
  { id: 'fluid_gradient', title: 'Fluid Gradient (OKLab)', fileName: 'FluidGradient.glsl', category: 'Procedural & Fluid', kind: 'Generator', paletteSpace: 'oklab', description: 'Smooth OKLab domain-warped multi-stop gradient compatible with the Web Palette Manager.' },
  { id: 'liquid_flow', title: 'Liquid Flow Ridges', fileName: 'LiquidFlow.glsl', category: 'Procedural & Fluid', kind: 'Generator', paletteSpace: 'linear', description: 'Flowing iridescent silk plasma waves modulated by beat and bass.' },
  { id: 'voronoi_caustics', title: 'Voronoi Caustics', fileName: 'VoronoiCaustics.glsl', category: 'Procedural & Fluid', kind: 'Generator', paletteSpace: 'linear', description: 'Animated cellular caustics and energy web that blends cleanly via Screen.' },
  { id: 'hyperdrive_tunnel', title: 'Hyperdrive Tunnel', fileName: 'HyperdriveTunnel.glsl', category: 'Procedural & Fluid', kind: 'Generator', paletteSpace: 'linear', description: 'Polar warp star tunnel accelerating on audio beat and bass hits.' },
  { id: 'film_grain', title: 'Analog Film Grain', fileName: 'FilmGrain.glsl', category: 'Cinematic & Lens', kind: 'Post-FX', paletteSpace: 'none', description: 'Luminance-weighted animated film grain to add organic texture and eliminate banding.' },
  { id: 'optical_lens', title: 'Optical Lens & Radial CA', fileName: 'OpticalLens.glsl', category: 'Cinematic & Lens', kind: 'Post-FX', paletteSpace: 'none', description: 'Barrel curvature, beat pump, and edge-weighted radial chromatic aberration.' },
  { id: 'halation_streaks', title: 'Halation & Anamorphic Streaks', fileName: 'HalationStreaks.glsl', category: 'Cinematic & Lens', kind: 'Post-FX', paletteSpace: 'linear', description: 'Warm film halation glow combined with horizontal anamorphic highlight streaks.' },
  { id: 'kaleidoscope', title: 'Kaleidoscope Mirror', fileName: 'Kaleidoscope.glsl', category: 'Geometric & Sci-Fi', kind: 'Post-FX', paletteSpace: 'none', description: 'N-fold polar symmetry with slow rotation and beat-reactive zoom.' },
  { id: 'synthwave_grid', title: 'Synthwave Horizon Grid', fileName: 'SynthwaveGrid.glsl', category: 'Geometric & Sci-Fi', kind: 'Generator', paletteSpace: 'linear', description: 'Scrolling 3D perspective neon wireframe grid beneath a sliced retro sunset.' },
  { id: 'crt_vhs', title: 'CRT & VHS Simulation', fileName: 'CrtVhs.glsl', category: 'Retro & Artistic', kind: 'Post-FX', paletteSpace: 'none', description: 'Curved CRT phosphor scanlines, VHS chroma bleed, and beat-reactive tracking jitter.' },
  { id: 'halftone_dither', title: 'Halftone & Bayer Dither', fileName: 'HalftoneDither.glsl', category: 'Retro & Artistic', kind: 'Post-FX', paletteSpace: 'linear', description: 'Stylized halftone dots and 4x4 ordered Bayer dithering with customizable ink/paper palette.' },
];
