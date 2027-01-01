#include "codeeditor.h"
#include "linenumberarea.h"
#include "ofhighlighter.h"
#include "ofintellisense.h"
#include "wbtheme.h"

#include <QPainter>
#include <QTextBlock>
#include <QMessageBox>
#include <QFile>
#include <QTextStream>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QRegularExpression>
#include <QCompleter>
#include <QAbstractItemView>
#include <QAbstractItemModel>
#include <QScrollBar>
#include <QKeyEvent>
#include <QSet>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>

namespace
{
enum CompletionRole
{
    CompletionKindRole = Qt::UserRole + 11,
    CompletionKindLabelRole = Qt::UserRole + 12
};

QString completionKindLabel(const QString &kind)
{
    if (kind == QLatin1String("key")) return QStringLiteral("Key");
    if (kind == QLatin1String("value")) return QStringLiteral("Value");
    if (kind == QLatin1String("directive")) return QStringLiteral("Directive");
    if (kind == QLatin1String("variable")) return QStringLiteral("Variable");
    if (kind == QLatin1String("cpp")) return QStringLiteral("C++");
    if (kind == QLatin1String("python")) return QStringLiteral("Python");
    if (kind == QLatin1String("bash") || kind == QLatin1String("shell")) return QStringLiteral("Shell");
    if (kind == QLatin1String("openfoam")) return QStringLiteral("OpenFOAM");
    if (kind == QLatin1String("header")) return QStringLiteral("Header");
    return QStringLiteral("Keyword");
}

QColor completionKindColor(const QString &kind)
{
    if (kind == QLatin1String("key")) return QColor(0x2B, 0x7D, 0xE9);
    if (kind == QLatin1String("value")) return QColor(0xD9, 0x8A, 0x1C);
    if (kind == QLatin1String("directive")) return QColor(0x8B, 0x5C, 0xF6);
    if (kind == QLatin1String("variable")) return QColor(0x0E, 0xA5, 0xA5);
    if (kind == QLatin1String("cpp")) return QColor(0x2C, 0x8C, 0x99);
    if (kind == QLatin1String("python")) return QColor(0x3B, 0x82, 0xC4);
    if (kind == QLatin1String("bash") || kind == QLatin1String("shell")) return QColor(0x4B, 0x8B, 0x5C);
    if (kind == QLatin1String("openfoam")) return QColor(0x2B, 0x8C, 0xFF);
    if (kind == QLatin1String("header")) return QColor(0x7B, 0x61, 0xE8);
    return QColor(0x64, 0x74, 0x8B);
}

QString completionKindGlyph(const QString &kind)
{
    if (kind == QLatin1String("key")) return QStringLiteral("K");
    if (kind == QLatin1String("value")) return QStringLiteral("=");
    if (kind == QLatin1String("directive")) return QStringLiteral("#");
    if (kind == QLatin1String("variable")) return QStringLiteral("$");
    if (kind == QLatin1String("cpp")) return QStringLiteral("C");
    if (kind == QLatin1String("python")) return QStringLiteral("P");
    if (kind == QLatin1String("bash") || kind == QLatin1String("shell")) return QStringLiteral("$");
    if (kind == QLatin1String("openfoam")) return QStringLiteral("O");
    if (kind == QLatin1String("header")) return QStringLiteral("H");
    return QStringLiteral("K");
}

// VS Code Light+-style suggestion rows: a coloured kind tile, the monospaced
// word with the typed prefix highlighted, and a muted kind label on the right.
class EditorCompletionDelegate : public QStyledItemDelegate
{
public:
    explicit EditorCompletionDelegate(QCompleter *completer, QObject *parent = nullptr)
        : QStyledItemDelegate(parent), m_completer(completer) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(360, 26);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = QRectF(option.rect).adjusted(0.0, 1.0, 0.0, -1.0);
        const bool selected = option.state & QStyle::State_Selected;
        const bool hover = option.state & QStyle::State_MouseOver;
        if (selected) {
            painter->setPen(QPen(QColor(0xC9, 0xDD, 0xF7), 1.0));
            painter->setBrush(QColor(0xE7, 0xF1, 0xFF));
            painter->drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);
        } else if (hover) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0xF4, 0xF8, 0xFD));
            painter->drawRoundedRect(r, 5.0, 5.0);
        }

        const QString kind = index.data(CompletionKindRole).toString();
        const QString kindLabel = index.data(CompletionKindLabelRole).toString();
        const QString text = index.data(Qt::DisplayRole).toString();

        // Kind tile.
        const QRectF tile(r.left() + 9.0, r.center().y() - 7.5, 15.0, 15.0);
        painter->setPen(Qt::NoPen);
        painter->setBrush(completionKindColor(kind));
        painter->drawRoundedRect(tile, 4.0, 4.0);
        painter->setFont(WbTheme::uiFont(9, QFont::Bold));
        painter->setPen(QColor("#FFFFFF"));
        painter->drawText(tile, Qt::AlignCenter, completionKindGlyph(kind));

        // Kind label (right).
        const QFont kindFont = WbTheme::uiFont(10);
        const QFontMetricsF kindFm(kindFont);
        const double kindW = kindFm.horizontalAdvance(kindLabel) + 2.0;
        const QRectF kindRect(r.right() - kindW - 10.0, r.top(), kindW, r.height());
        painter->setFont(kindFont);
        painter->setPen(selected ? QColor("#4F74A8") : QColor("#8594A8"));
        painter->drawText(kindRect, Qt::AlignRight | Qt::AlignVCenter, kindLabel);

        // Suggestion text with the typed prefix highlighted.
        const double textLeft = tile.right() + 9.0;
        const double textWidth = kindRect.left() - 12.0 - textLeft;
        if (textWidth > 16.0) {
            painter->save();
            painter->setClipRect(QRectF(textLeft - 1.0, r.top(), textWidth + 2.0, r.height()));
            const QFont normalFont = WbTheme::monoFont(12);
            QFont matchFont = normalFont;
            matchFont.setWeight(QFont::DemiBold);
            const QString prefix = m_completer ? m_completer->completionPrefix() : QString();
            const int matchAt = prefix.isEmpty() ? -1 : text.indexOf(prefix, 0, Qt::CaseInsensitive);
            double x = textLeft;
            auto drawPart = [&](const QString &part, const QFont &font, const QColor &color) {
                if (part.isEmpty())
                    return;
                painter->setFont(font);
                painter->setPen(color);
                const QFontMetricsF fm(font);
                painter->drawText(QPointF(x, r.center().y() + fm.ascent() / 2.0 - fm.descent() / 2.0),
                                  part);
                x += fm.horizontalAdvance(part);
            };
            const QColor ink(selected ? QColor("#122A4A") : QColor("#1E2A3A"));
            if (matchAt >= 0) {
                drawPart(text.left(matchAt), normalFont, ink);
                drawPart(text.mid(matchAt, prefix.size()), matchFont, QColor("#0B57D0"));
                drawPart(text.mid(matchAt + prefix.size()), normalFont, ink);
            } else {
                drawPart(text, normalFont, ink);
            }
            painter->restore();
        }
        painter->restore();
    }

private:
    QCompleter *m_completer = nullptr;
};
}

// ── Keyword sets ────────────────────────────────────────────────
static const QStringList& cppKeywords() { static const QStringList words = {
    // ── C++ Language keywords ──
    "class","struct","enum","union","namespace","using","typedef",
    "template","typename","const","constexpr","consteval","constinit",
    "static","extern","inline","virtual","override","final","explicit",
    "public","private","protected","friend","mutable","volatile",
    "if","else","switch","case","default","break","continue","return","goto",
    "for","while","do","try","catch","throw","noexcept","co_await","co_return","co_yield",
    "new","delete","sizeof","typeid","alignof","alignas","thread_local",
    "dynamic_cast","static_cast","const_cast","reinterpret_cast",
    "void","bool","char","short","int","long","float","double","auto","decltype",
    "nullptr","true","false","this","operator","sizeof","requires","concept",
    "include","define","ifdef","ifndef","endif","pragma","error","undef",
    "signed","unsigned","wchar_t","char8_t","char16_t","char32_t",
    "and","or","not","xor","bitand","bitor","compl","and_eq","or_eq","xor_eq","not_eq",
    // ── STL Containers ──
    "std","vector","deque","list","forward_list","set","multiset","map","multimap",
    "unordered_set","unordered_multiset","unordered_map","unordered_multimap",
    "stack","queue","priority_queue","array","span","bitset","valarray",
    "pair","tuple","optional","variant","any","string","string_view","wstring",
    "u16string","u32string","basic_string","initializer_list",
    // ── STL Iterators & Algorithms ──
    "iterator","const_iterator","reverse_iterator","begin","end","cbegin","cend",
    "rbegin","rend","crbegin","crend","size","empty","clear","insert","emplace",
    "emplace_back","push_back","push_front","pop_back","pop_front","front","back","at",
    "find","find_if","count","count_if","sort","stable_sort","transform","copy",
    "copy_if","remove","remove_if","replace","replace_if","reverse","rotate",
    "unique","lower_bound","upper_bound","binary_search","equal_range",
    "for_each","accumulate","min","max","minmax","swap","move","forward",
    "all_of","any_of","none_of","partition","merge","shuffle","sample",
    // ── STL Stream I/O ──
    "iostream","fstream","sstream","stringstream","ifstream","ofstream",
    "cin","cout","cerr","clog","endl","flush","getline","read","write",
    "ios","ios_base","streambuf","filebuf","stringbuf",
    // ── Smart Pointers & Memory ──
    "unique_ptr","shared_ptr","weak_ptr","make_unique","make_shared",
    "allocator","enable_shared_from_this","scoped_lock","lock_guard",
    // ── Utilities ──
    "chrono","thread","mutex","condition_variable","future","promise","async",
    "atomic","functional","bind","function","mem_fn","reference_wrapper",
    "type_traits","is_same","is_base_of","enable_if","conditional",
    "ratio","random","numeric_limits","clamp","exchange",
    "filesystem","path","directory_iterator","recursive_directory_iterator",
    "format","print","println","expected",
    // ── C Standard Library ──
    "printf","scanf","fprintf","sprintf","fopen","fclose","fread","fwrite",
    "malloc","calloc","realloc","free","memcpy","memmove","memset","memcmp",
    "strlen","strcpy","strcmp","strcat","sprintf_s","strcpy_s",
    "assert","errno","perror","exit","abort","atexit",
    // ── OpenFOAM specific (keep in cpp list for C++ mode) ──
    "volVectorField","volScalarField","volTensorField","volSymmTensorField",
    "surfaceScalarField","surfaceVectorField","surfaceTensorField",
    "pointScalarField","pointVectorField","pointTensorField",
    "dimensionedScalar","dimensionedVector","dimensionedTensor",
    "IOdictionary","IOobject","IOField","autoPtr","tmp","PtrList",
    "fvMesh","polyMesh","fvPatch","polyPatch","fvPatchField","fvsPatchField",
    "Foam","runTime","mesh","time","argList","Info","Warning","FatalError",
    "OStringStream","IStringStream","HashTable","UList","Field","List",
    "word","token","dictionary","entry","regExp","fileName",
}; return words; }

static const QStringList& pyKeywords() { static const QStringList words = {
    "False","None","True","and","as","assert","async","await","break",
    "class","continue","def","del","elif","else","except","finally",
    "for","from","global","if","import","in","is","lambda","nonlocal",
    "not","or","pass","raise","return","try","while","with","yield",
    "self","cls","__init__","__name__","__main__","__file__",
    "print","range","len","list","dict","set","tuple","str","int","float","bool",
    "open","read","write","append","close","with",
    "import","from","numpy","matplotlib","pandas",
    "def","return","if","else","elif","for","while","break","continue",
}; return words; }

static const QStringList& ofKeywords() { static const QStringList words = {
    // ── Dictionary structure ──
    "FoamFile","version","format","class","object","location",
    "boundaryField","internalField","dimensions","uniform","nonuniform",
    "type","value","gradient","refValue","refGradient","valueFraction",
    "inletValue","outletValue","freestreamValue","phi","rho","rhoInlet",
    "flowRate","massFlowRate","volumetricFlowRate","extrapolateProfile",
    // ── Basic BCs ──
    "fixedValue","uniformFixedValue","zeroGradient","fixedGradient",
    "mixed","calculated","scaledFixedValue","uniformFixedGradient",
    "fixedMean","prghPressure","fixedFluxPressure","fixedPressureCompressibleDensity",
    "fixedFluxExtrapolatedPressure",
    // ── Wall BCs ──
    "noSlip","slip","partialSlip","movingWallVelocity","rotatingWallVelocity",
    "translatingWallVelocity","fixedNormalSlip","activeBaffleVelocity",
    // ── Wall functions ──
    "kqRWallFunction","epsilonWallFunction","omegaWallFunction",
    "nutkWallFunction","nutUSpaldingWallFunction","nutkRoughWallFunction",
    "nutURoughWallFunction","nutLowReWallFunction","nutUWallFunction",
    "nutUBlendedWallFunction","nutUTabulatedWallFunction",
    "kLowReWallFunction","alphatWallFunction",
    // ── Inlet BCs ──
    "flowRateInletVelocity","pressureInletOutletVelocity","pressureInletVelocity",
    "pressureDirectedInletVelocity","pressureNormalInletOutletVelocity",
    "surfaceNormalFixedValue","cylindricalInletVelocity",
    "swirlFlowRateInletVelocity","turbulentIntensityKineticEnergyInlet",
    "turbulentInlet","turbulentDFSEMInlet","turbulentDigitalFilterInlet",
    "fixedProfile","interstitialInletVelocity","swirlFanVelocity",
    "pressureDirectedInletOutletVelocity","pressureInletOutletParSlipVelocity",
    "pressureInletUniformVelocity","pressurePIDControlInletVelocity",
    "rotatingPressureInletOutletVelocity","variableHeightFlowRateInletVelocity",
    "uniformNormalFixedValue",
    // ── Outlet BCs ──
    "inletOutlet","outletInlet","advective","waveTransmissive",
    "freestream","freestreamVelocity","freestreamPressure",
    "supersonicFreestream","outletMappedUniformInlet",
    "flowRateOutletVelocity","matchedFlowRateOutletVelocity",
    "outletPhaseMeanVelocity","outletMachNumberPressure",
    "acousticWaveTransmissive","fixedMeanOutletInlet",
    "fluxCorrectedVelocity","uniformInletOutlet",
    // ── Pressure BCs ──
    "totalPressure","uniformTotalPressure","prghTotalPressure",
    "fanPressure","uniformDensityHydrostaticPressure",
    "prghTotalHydrostaticPressure","plenumPressure",
    "rotatingTotalPressure","syringePressure","waveSurfacePressure",
    "variableHeightFlowRate","phaseHydrostaticPressure",
    "prghPermeableAlphaTotalPressure",
    // ── Temperature ──
    "totalTemperature","inletOutletTotalTemperature",
    // ── Mapped / Coupled ──
    "mappedFixedValue","timeVaryingMappedFixedValue","mappedMixed",
    "mappedFlowRate","mappedFixedInternalValue","mappedVelocityFluxFixedValue",
    // ── Coded ──
    "codedFixedValue","codedMixed",
    // ── Jump / Special ──
    "fixedJump","fixedJumpAMI","uniformJump","uniformJumpAMI",
    "interfaceCompression",
    // ── Constraint ──
    "empty","symmetry","symmetryPlane","wedge","cyclic","cyclicAMI",
    "cyclicACMI","cyclicSlip","processor","processorCyclic","patch","wall",
    // ── Schemes ──
    "ddtSchemes","gradSchemes","divSchemes","laplacianSchemes",
    "interpolationSchemes","snGradSchemes","fluxRequired",
    "Euler","backward","steadyState","CrankNicolson","localEuler",
    "Gauss","linear","leastSquares","corrected","orthogonal","limited",
    "limitedLinear","linearUpwind","upwind","vanLeer","QUICK","midPoint",
    "cellLimited","cellMDLimited","pointCellsLeastSquares",
    // ── Solvers ──
    "solvers","relaxationFactors","PIMPLE","SIMPLE","PISO",
    "residualControl","nOuterCorrectors","nCorrectors","momentumPredictor",
    "nNonOrthogonalCorrectors","pRefCell","pRefValue","pRefPoint",
    "tolerance","relTol","preconditioner","smoother",
    "PCG","PBiCG","PBiCGStab","GAMG","smoothSolver",
    "DIC","DILU","diagonal","DILUGaussSeidel","GaussSeidel",
    // ── Mesh / blockMesh ──
    "convertToMeters","vertices","blocks","edges","boundary","faces",
    "neighbour","owner","points","arc","spline","polyLine","simpleGrading",
    "hex","wedge","symmetryPlane","emptyPatch","wallPatch",
    // ── controlDict ──
    "application","startFrom","startTime","stopAt","endTime","deltaT",
    "writeControl","writeInterval","purgeWrite","writeFormat","writePrecision",
    "writeCompression","timeFormat","timePrecision","runTimeModifiable",
    "adjustTimeStep","maxCo","maxDeltaT","functions","libs",
    "timeStep","clockTime","cpuTime","runTime","adjustableRunTime",
    // ── decomposeParDict ──
    "numberOfSubdomains","method","simple","hierarchical","scotch","metis",
    "manual","coeffs","n","preservePatches",
    // ── snappyHexMesh ──
    "castellatedMesh","snap","addLayers","geometry","refinementSurfaces",
    "resolveFeatureAngle","features","refinementRegions","locationInMesh",
    "maxGlobalCells","maxLocalCells","minRefinementCells","nCellsBetweenLevels",
    "allowFreeStandingZoneFaces","nSmoothPatch","tolerance","nSolveIter",
    "nRelaxIter","nSurfaceLayers","expansionRatio","finalLayerThickness",
    "minThickness","featureAngle","slipFeatureAngle","maxNonOrtho",
    "maxBoundarySkewness","maxInternalSkewness","maxConcave","minVol",
    "minTetQuality","minArea","minTwist","mergeTolerance",
    // ── Field names ──
    "U","p","p_rgh","k","epsilon","omega","nut","alphat","T","alpha",
    "phi","rho","thermo:mu","thermo:psi","thermo:alpha","Cp","Cv",
    "nuTilda","R","tau","vorticity","Q","yPlus","wallShearStress",
    // ── Turbulence model names ──
    "laminar","kEpsilon","kOmega","kOmegaSST","kOmegaSSTLM",
    "RNGkEpsilon","realizableKE","LaunderSharmaKE","kOmega2006",
    "v2f","LRR","SSG","EBRSM",
    "Smagorinsky","WALE","dynamicKEqn","kEqn","dynamicLagrangian",
    "DeardorffDiffStress","SpalartAllmaras",
    // ── Turbulence parameters ──
    "Cmu","C1","C2","C3","Ceps2","sigmak","sigmaEps","sigmaOmega",
    "alphaK1","alphaOmega1","alphaOmega2","beta1","beta2","betaStar",
    "gamma1","gamma2","Ce","Ck","Bk","kappa","E","Prt","Prt",
    "turbulence","printCoeffs","RAS","LES",
    // ── Common OpenFOAM objects ──
    "runTime","mesh","time","argList","Info","Warning","FatalError",
    "IOdictionary","IOobject","IOField","autoPtr","tmp","PtrList",
    "Switch","word","scalar","vector","tensor","symmTensor","sphericalTensor",
    "label","HashTable","dictionary","Foam","endl","nl","tab",
    // ── OpenFOAM v2012–v2512 Solvers ──
    // Basic incompressible
    "icoFoam","simpleFoam","pisoFoam","pimpleFoam",
    "porousSimpleFoam","SRFSimpleFoam","SRFPimpleFoam",
    "nonNewtonianIcoFoam","boundaryFoam","shallowWaterFoam",
    // Compressible
    "rhoCentralFoam","rhoPimpleFoam","rhoSimpleFoam","rhoPorousSimpleFoam",
    "sonicFoam","sonicLiquidFoam","sonicDyMFoam",
    "rhoReactingFoam","rhoReactingBuoyantFoam","rhoPimpleAdiabaticFoam",
    // Multiphase — interFoam family
    "interFoam","interIsoFoam","interMixingFoam",
    "interPhaseChangeFoam","interPhaseChangeDyMFoam",
    "compressibleInterFoam","compressibleInterIsoFoam",
    "compressibleInterDyMFoam","compressibleMultiphaseInterFoam",
    "compressibleInterFilmFoam","multiphaseInterFoam",
    "interCondensatingEvaporatingFoam","icoReactingMultiphaseInterFoam",
    "twoLiquidMixingFoam","liquidFilmFoam",
    // Multiphase — Euler-Euler
    "multiphaseEulerFoam","reactingMultiphaseEulerFoam",
    "reactingTwoPhaseEulerFoam","twoPhaseEulerFoam",
    // Multiphase — cavitation / drift
    "cavitatingFoam","cavitatingDyMFoam","driftFluxFoam",
    // Multiphase — free surface
    "potentialFreeSurfaceFoam","potentialFreeSurfaceDyMFoam",
    // Multiphase — VoF phase change etc
    "VoFSolidificationMeltingSource",
    // Buoyancy / heat transfer
    "buoyantPimpleFoam","buoyantSimpleFoam",
    "buoyantBoussinesqPimpleFoam","buoyantBoussinesqSimpleFoam",
    "chtMultiRegionFoam","chtMultiRegionSimpleFoam",
    "chtMultiRegionTwoPhaseEulerFoam","thermoFoam","chemFoam",
    // Combustion / reacting
    "reactingFoam","reactingParcelFoam","reactingHeterogenousParcelFoam",
    "sprayFoam","sprayDyMFoam","engineFoam","coldEngineFoam",
    "coalChemistryFoam","XiFoam","XiDyMFoam","XiEngineFoam",
    "fireFoam","PDRFoam","PDRFoamAutoRefine",
    "simpleSprayFoam","simpleCoalParcelFoam","simpleReactingParcelFoam",
    // Lagrangian
    "DPMFoam","DPMDyMFoam","MPPICFoam","MPPICDyMFoam","MPPICInterFoam",
    "kinematicParcelFoam","uncoupledKinematicParcelFoam",
    "uncoupledKinematicParcelDyMFoam",
    "icoUncoupledKinematicParcelFoam","icoUncoupledKinematicParcelDyMFoam",
    "particleFoam",
    // Solid stress
    "solidDisplacementFoam","solidEquilibriumDisplacementFoam","solidFoam",
    // DNS / molecular
    "dnsFoam","dsmcFoam","mdFoam","mdEquilibrationFoam",
    // Electromagnetics / MHD
    "electrostaticFoam","magneticFoam","mhdFoam",
    // Financial
    "financialFoam",
    // Overset (v1912+)
    "overSimpleFoam","overPimpleDyMFoam","overInterDyMFoam",
    "overCompressibleInterDyMFoam","overBuoyantPimpleDyMFoam",
    "overRhoSimpleFoam","overRhoPimpleDyMFoam","overPotentialFoam",
    "overLaplacianDyMFoam","overInterPhaseChangeDyMFoam",
    // Acoustic
    "acousticFoam",
    // Surfactant
    "surfactantFoam","sphereSurfactantFoam",
    // Adjoint
    "adjointShapeOptimizationFoam","adjointOptimisationFoam",
    // Solitary / other
    "laplacianFoam","potentialFoam","scalarTransportFoam",
    // v2306+ modular solver framework
    "foamRun","foamMultiRun",
    // fvModels (v2112+)
    "fvModels","fvConstraints","fvOptions",
    // Function objects
    "functionObjects","fieldAverage","forceCoeffs","forces","probes",
    "sampledSet","streamlines","cuttingPlane","isoSurface",
    "wallShearStress","yPlus","Q","vorticity","Lambda2","fieldMinMax",
    "residuals","CourantNo","Pe","turbulenceFields","scalarTransport",
    "age","comfort","heatTransferCoeff","particles",
    // Overset / immersed boundary
    "overset","cellCellStencil","inverseDistance","cellVolumeWeight",
    // Multiphase additions
    "interfaceProperties","surfaceTensionForce","phaseSystem",
    "multiphaseEulerFoam","twoPhaseSystem","compressibleInterFoam",
    "cavitatingFoam","driftFluxFoam","VoF","EulerEuler",
    // Thermophysical / species
    "thermophysicalProperties","thermoType","heRhoThermo","hePsiThermo",
    "sensibleEnthalpy","sensibleInternalEnergy","speciesTable",
    "specie","mixture","reactingMixture","chemistryReader",
    "combustionModel","radiationModel","fvDOM","viewFactor",
    // Dynamic mesh
    "dynamicFvMesh","dynamicMotionSolverFvMesh","displacementLaplacian",
    "solidBodyMotionFunction","rotatingMotion","linearMotion",
    "oscillatingRotatingMotion","tabulated6DoFMotion","multiSolidBodyMotion",
    // Rigid body
    "rigidBodyDynamics","sixDoFRigidBodyMotion","restraints","constraints",
    "Coulomb","linearSpring","sphericalAngularSpring",
    // New BCs (v2012+)
    "externalCoupledTemperature","turbulentTemperatureCoupledBaffleMixed",
    "humidityTemperatureCoupledMixed","externalWallHeatFluxTemperature",
    "contactAngleForce","characteristicPressureInletOutletVelocity",
    "buoyancyPressure","nonNewtonianViscosityWallFunction",
    "greyDiffusiveRadiationViewFactor","oversetPressure",
    "multiphaseStabilizedTurbulence","acousticWaveTransmissivePressure",
    // DES / DDES / IDDES models
    "SpalartAllmarasDES","SpalartAllmarasDDES","SpalartAllmarasIDDES",
    "kOmegaSSTDES","kOmegaSSTDDES","kOmegaSSTIDDES",
    "kOmegaSSTDensityDES","kOmegaSSTDensityDDES",
    // Transition models
    "gammaReTheta","kOmegaSSTLM","kOmegaSSTSAS",
    // ── 0/ directory files & setFieldsDict ──
    "setFieldsDict","defaultFieldValues","regions","fieldValues",
    "volScalarFieldValue","volVectorFieldValue","boxToCell","sphereToCell",
    "surfaceToCell","cellToCell","setField","fieldCoeffs",
    // ── constant/ directory files ──
    // transportProperties
    "transportProperties","transportModel","nu","nuInf","kappa",
    "CrossPowerLaw","BirdCarreau","HerschelBulkley","powerLaw",
    // thermophysicalProperties
    "thermophysicalProperties","thermoType","heRhoThermo","hePsiThermo",
    "mixture","specie","equationOfState","thermodynamics","transport",
    "energySensible","energyAbsolute","sensibleEnthalpy","sensibleInternalEnergy",
    "perfectGas","PengRobinsonGas","icoPolynomial","hPolynomial",
    "janafThermo","hTabular","constantTransport","sutherlandTransport",
    "polynomialTransport","tabulatedTransport","unityLewisTransport",
    "As","Ts","Pr","Prt","Cp","Cv","mu","muf","alphat",
    // g (gravitational acceleration)
    "g","dimensions","gravitationalAcceleration",
    // momentumTransport (v2112+)
    "momentumTransport","laminar","RAS","LES","turbulence",
    "simulationType","printCoeffs","relaxation",
    // physicalProperties (v2112+)
    "physicalProperties","phaseChange","interface",
    // radiationProperties
    "radiationProperties","radiationModel","solarLoad","absorptionEmissionModel",
    "scatterModel","sootModel","transmissivityModel","viewFactorModel",
    "opaqueSolid","greyMean","greyGrey","fvDOM","P1","P1Iso",
    "absorptionCoefficient","emissivity","emissivityCoeffs",
    // combustionProperties
    "combustionProperties","combustionModel","ignition","flameletModel",
    "PaSR","EDC","eddyDissipation","infinitelyFastChemistry",
    // phaseProperties
    "phaseProperties","phases","sigma","surfaceTension","phasePair",
    // chemistryProperties
    "chemistryProperties","chemistrySolver","chemistryReader",
    "ODE","EulerImplicit","standardChemistryModel","TDACChemistryModel",
    "reactions","species","thermoPhysics",
    // ── system/ directory files ──
    // sampleDict / function objects
    "sampleDict","sets","surfaces","sampleScheme","sampleFormat",
    "setFormat","surfaceFormat","interpolationScheme","fields",
    "cloud","line","face","midPoint","midPointAndFace","uniform",
    "vtk","raw","ensight","csv","json","gnuplot",
    // surfaceFeatureExtract
    "surfaceFeatureExtractDict","extractionMethod","extractFromSurface",
    "extractFromFile","includedAngle","writeFeatureMesh",
    // mapFields
    "mapFieldsDict","mapMethod","consistent","patchMap","cuttingPatches",
    // setFields / topoSet
    "topoSetDict","actions","source","name","type","action",
    "cellSet","faceSet","pointSet","faceZoneSet","cellZoneSet",
    "clear","new","add","delete","subset","invert",
    // forces function object
    "forceCoeffs","forceCoeff","coefficient","drag","lift","sideForce",
    "momentCoeff","liftDir","dragDir","pitchAxis","magUInf","lRef","Aref",
    "force","moment","pressureForce","viscousForce","porousForce",
    // probes
    "probes","probeLocations","fieldsToSample",
    // residuals
    "residuals","fieldsToPlot","residual",
    // fieldAverage
    "fieldAverage","periodic","restartPeriodic","mean","prime2Mean",
    // streamline
    "streamline","seedSet","U","trackForward","lifeTime","nSubCycles",
    // cutting plane / iso surface
    "cuttingPlane","plane","isoSurface","isoValue","interpolate",
    // vorticity / Q / Lambda2
    "vorticity","Q","Lambda2","enstrophy","helicity",
    // wall functions
    "wallFunction","Cmu","kappa","E","yPlusLam",
    // postProcessing dicts
    "postProcessing","graphs","graphFormat","plot",
    // solver controls
    "cache","agglomeration","mergeLevels","nPreSweeps","nPostSweeps",
    "nFinestSweeps","scale","minIter","maxIter","direct","interface",
    "faster","smoother","nSweeps","interpolateCorrection",
    "GaussSeidel","symGaussSeidel","FDICSmoother","nonBlockingGaussSeidel",
    // fvConstraints (v2112+)
    "fvConstraints","limitPressure","limitTemperature","limitVelocity",
    "fixedTemperatureConstraint","fixedValueConstraint",
    "meanVelocityForce","meanVelocityForceCoeffs",
    // common dict entries
    "debug","debugSwitches","infoSwitches","optimisationSwitches",
    "dimensionsSet","globalIndex","processorCase","distributed",
    "roots","case","system","constant","time","region",
    "controlDict","fvSchemes","fvSolution","createPatchDict",
    "renumberMeshDict","refineMeshDict","extrudeMeshDict",
    "mirrorMeshDict","transformPointsDict","surfaceTransformPointsDict",
    // ── Shell / run scripts ──
    "Allrun","Allclean","Allmesh","Allrun-parallel","Alltest",
    "Allprepare","Allpre","Allconfigure",
    "runApplication","runParallel",
    "getApplication","getNumberOfProcessors",
    "Foam::Time","Foam::argList","Foam::OSspecific",
    "blockMesh","decomposePar","reconstructPar","renumberMesh",
    "snappyHexMesh","checkMesh","createPatch","extrudeMesh",
    "mirrorMesh","transformPoints","surfaceTransformPoints",
    "topoSet","subsetMesh","refineMesh","stitchMesh","splitMeshRegions",
    "mapFields","setFields","sample","postProcess",
    "paraFoam","touch","overWrite","collapseEdges","splitMesh",
    "surfaceFind","surfaceSplitByPatch","surfaceRedistributePar",
}; return words; }

// ── Constructor ─────────────────────────────────────────────────
CodeEditor::CodeEditor(QWidget *parent)
    : QPlainTextEdit(parent)
{
    m_lineNumberArea = new LineNumberArea(this);
    m_highlighter = new OFHighlighter(document());

    // Base font follows the shared theme monospace stack resolved by WbTheme
    // (never a hard-coded single face). WorkbenchWindow applies the same
    // WbTheme::monoFont(13) when creating editor tabs.
    setFont(WbTheme::monoFont(13));
    // One tab stop = four monospace cells of the active editor font.
    setTabStopDistance(QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')) * 4.0);

    setLineWrapMode(QPlainTextEdit::NoWrap);

    connect(this, &QPlainTextEdit::blockCountChanged,
            this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest,
            this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged,
            this, &CodeEditor::highlightCurrentLine);

    setupCompleter();

    updateLineNumberAreaWidth(0);
    highlightCurrentLine();
}

// ── Completion popup card ───────────────────────────────────────
// Styled on the QCompleter popup (a plain QAbstractItemView created by
// QCompleter::popup()), not on the editor.  Rows are painted by
// EditorCompletionDelegate; the stylesheet only provides the rounded card.
static QString completerPopupStyleSheet()
{
    return QStringLiteral(
        "QAbstractItemView {"
        "  background-color: #FFFFFF;"
        "  color: #1F2A3A;"
        "  border: 1px solid #C9D4E2;"
        "  border-radius: 8px;"
        "  padding: 4px;"
        "  outline: 0;"
        "}"
        "QAbstractItemView::item { padding: 0px; border: none; }");
}

// ── Auto-completion ─────────────────────────────────────────────
void CodeEditor::setupCompleter()
{
    m_completer = new QCompleter(this);
    m_completer->setWidget(this);
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_completer->setFilterMode(Qt::MatchContains);
    m_completer->setMaxVisibleItems(12);

    m_completionModel = new QStandardItemModel(m_completer);
    m_completer->setModel(m_completionModel);

    // QCompleter creates its popup lazily as a top-level QAbstractItemView, so
    // neither the editor font nor the editor stylesheet reaches it. Set the
    // font on the popup itself (instead of a QSS font-family) so the shared
    // WbTheme monospace stack is honoured, then style the view. Style after
    // setModel(), because QCompleter re-applies Qt::Popup to the popup there.
    // WA_TranslucentBackground only turns into a layered window on Windows
    // when the window is frameless, so request that hint too; it lets the 6px
    // rounded corners show through instead of leaving opaque square corners.
    if (QAbstractItemView *popup = m_completer->popup()) {
        popup->setWindowFlag(Qt::FramelessWindowHint, true);
        popup->setFont(WbTheme::monoFont(12));
        popup->setStyleSheet(completerPopupStyleSheet());
        popup->setAttribute(Qt::WA_TranslucentBackground, true);
        popup->setMouseTracking(true);
        popup->setItemDelegate(new EditorCompletionDelegate(m_completer, popup));
    }

    connect(m_completer, QOverload<const QString &>::of(&QCompleter::activated),
            this, &CodeEditor::insertCompletion);
}

QList<OFSuggestion> CodeEditor::completionSuggestions() const
{
    QList<OFSuggestion> result;
    QSet<QString> seen;
    auto appendEntries = [&](const QList<OFSuggestion> &entries) {
        for (const OFSuggestion &entry : entries) {
            if (entry.text.isEmpty() || seen.contains(entry.text))
                continue;
            seen.insert(entry.text);
            result.append(entry);
        }
    };
    auto appendWords = [&](const QStringList &words, const QString &kind) {
        QList<OFSuggestion> entries;
        entries.reserve(words.size());
        for (const QString &word : words)
            entries.append(OFSuggestion{ word, kind });
        appendEntries(entries);
    };

    // Keep language sets separate, exactly as before; only the presentation
    // (kind icons / labels) is new.
    switch (m_language) {
    case FileLanguage::Python:
        if (m_acPython) appendWords(pyKeywords(), QStringLiteral("python"));
        break;
    case FileLanguage::Cpp:
    case FileLanguage::CppHeader:
    case FileLanguage::C:
        if (m_acCpp) appendWords(cppKeywords(), QStringLiteral("cpp"));
        break;
    case FileLanguage::OpenFOAM:
        if (m_acOF) {
            // Keys and common values observed for this dictionary in the
            // bundled vscode-openfoam index, then the broader vocabulary.
            appendEntries(OFIntellisense::suggestionsForFile(m_filePath));
            appendWords(ofKeywords(), QStringLiteral("openfoam"));
        }
        if (m_acCpp) appendWords(cppKeywords(), QStringLiteral("cpp"));
        break;
    case FileLanguage::CMake:
        if (m_acCpp) appendWords(cppKeywords(), QStringLiteral("cpp"));
        break;
    case FileLanguage::Bash:
        if (m_acCpp) appendWords(cppKeywords(), QStringLiteral("cpp"));
        if (m_acOF)  appendWords(ofKeywords(), QStringLiteral("openfoam")); // Allrun/Allclean scripts
        break;
    default:
        if (m_acCpp)    appendWords(cppKeywords(), QStringLiteral("cpp"));
        if (m_acPython) appendWords(pyKeywords(), QStringLiteral("python"));
        if (m_acOF) {
            appendEntries(OFIntellisense::suggestionsForFile(m_filePath));
            appendWords(ofKeywords(), QStringLiteral("openfoam"));
        }
        break;
    }
    return result;
}

void CodeEditor::populateCompletionModel(const QList<OFSuggestion> &entries)
{
    if (!m_completionModel)
        return;
    m_completionModel->clear();
    for (const OFSuggestion &entry : entries) {
        auto *item = new QStandardItem(entry.text);
        item->setEditable(false);
        item->setData(entry.kind, CompletionKindRole);
        // Keyword-specific settings carry the detail from the vscode-openfoam
        // knowledge base (e.g. "boundary condition", "solver · ...").
        item->setData(entry.detail.isEmpty() ? completionKindLabel(entry.kind) : entry.detail,
                      CompletionKindLabelRole);
        m_completionModel->appendRow(item);
    }
}

// ── Handle automatic brace/code formatting ──
void CodeEditor::handleAutoIndent(QKeyEvent *e)
{
    Q_UNUSED(e);
    QTextCursor cursor = textCursor();
    int cursorPos = cursor.positionInBlock();
    QString lineText = cursor.block().text();

    // Get leading whitespace
    int indent = 0;
    while (indent < lineText.length() && (lineText[indent] == ' ' || lineText[indent] == '\t'))
        indent++;
    QString ws = lineText.left(indent);

    // Check: are we inside { } with a closing brace after cursor?
    QString afterCursor = lineText.mid(cursorPos).trimmed();
    bool hasClosingBrace = afterCursor == "}" ||
                           (afterCursor.startsWith('}') && afterCursor.length() <= 2);

    QString trimmed = lineText.trimmed();
    bool endsWithBrace = trimmed.endsWith('{') || trimmed.endsWith(':');

    cursor.beginEditBlock();

    if (hasClosingBrace && cursorPos < lineText.length()) {
        // Push closing } to a new line
        // Remove the } from current line
        int bracePos = lineText.indexOf('}', cursorPos);
        cursor.setPosition(cursor.block().position() + bracePos);
        cursor.setPosition(cursor.block().position() + bracePos + 1, QTextCursor::KeepAnchor);
        QString braceText = cursor.selectedText(); // should be "}"
        // Also capture any trailing whitespace/semicolon
        cursor.setPosition(cursor.block().position() + bracePos);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        QString trail = cursor.selectedText();
        cursor.removeSelectedText();

        // Add newline + indent + cursor, then closing brace on next line
        cursor.movePosition(QTextCursor::EndOfBlock);
        setTextCursor(cursor);
        QString innerWs = ws + "    ";
        cursor.insertText("\n" + innerWs + "\n" + ws + "}");
        // Reposition cursor to the inner indented line
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::Up, QTextCursor::MoveAnchor);
        cursor.movePosition(QTextCursor::EndOfBlock);
        setTextCursor(cursor);
    } else if (endsWithBrace) {
        // Line ends with { or : → indent next line
        cursor.movePosition(QTextCursor::EndOfBlock);
        setTextCursor(cursor);
        cursor.insertText("\n" + ws + "    ");
        setTextCursor(cursor);
    } else {
        // Normal: preserve indentation
        cursor.movePosition(QTextCursor::EndOfBlock);
        setTextCursor(cursor);
        cursor.insertText("\n" + ws);
        setTextCursor(cursor);
    }
    cursor.endEditBlock();
}

void CodeEditor::handleBraceCompletion()
{
    QTextCursor cursor = textCursor();
    // Get current line's indentation
    cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
    QString lineText = cursor.selectedText();
    int indent = 0;
    while (indent < lineText.length() && (lineText[indent] == ' ' || lineText[indent] == '\t'))
        indent++;
    QString ws = lineText.left(indent);

    // Insert { and } with proper indentation and cursor between them
    cursor.clearSelection();
    cursor.movePosition(QTextCursor::EndOfBlock);
    setTextCursor(cursor);
    cursor.beginEditBlock();
    if (cursor.atBlockEnd() && cursor.position() == cursor.block().position() + cursor.block().length() - 1)
        cursor.insertText(" {");
    else
        cursor.insertText("{");
    cursor.insertText("\n" + ws + "    \n" + ws + "}");
    cursor.movePosition(QTextCursor::Up);
    cursor.movePosition(QTextCursor::EndOfBlock);
    cursor.endEditBlock();
    setTextCursor(cursor);
}

// ── Header file completions ──
static QStringList headerFiles() { return {
    // C standard
    "assert.h","ctype.h","errno.h","float.h","limits.h","math.h",
    "stddef.h","stdio.h","stdlib.h","string.h","time.h",
    // C++ standard
    "algorithm","array","atomic","bitset","chrono","cmath",
    "complex","deque","exception","filesystem","forward_list",
    "fstream","functional","future","initializer_list","iomanip",
    "ios","iostream","istream","iterator","list","map",
    "memory","mutex","numeric","optional","ostream","queue",
    "random","ranges","regex","set","span","sstream","stack",
    "stdexcept","streambuf","string","string_view","strstream",
    "thread","tuple","type_traits","unordered_map","unordered_set",
    "utility","variant","vector",
    // OpenFOAM
    "argList.H","autoPtr.H","dictionary.H","dimensionedType.H",
    "fvCFD.H","fvMesh.H","fvPatchField.H","IOdictionary.H","IOobject.H",
    "OFstream.H","polyMesh.H","runTimeSelectionTable.H","Time.H","tmp.H",
    "volFields.H","surfaceFields.H","pointFields.H","tensor.H",
    "transform.H","wallDist.H","vector.H","scalar.H","Switch.H",
    "forces.H","functionObject.H","messageStream.H",
};}

QString CodeEditor::completionPrefix() const
{
    const QTextCursor tc = textCursor();
    const QString line = tc.block().text();
    const int pos = qBound(0, tc.positionInBlock(), int(line.size()));
    int start = pos;
    while (start > 0) {
        const QChar ch = line.at(start - 1);
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('.')
            || ch == QLatin1Char('-') || ch == QLatin1Char('#') || ch == QLatin1Char('$')) {
            --start;
        } else {
            break;
        }
    }
    return line.mid(start, pos - start);
}

void CodeEditor::insertCompletion(const QString &text)
{
    QTextCursor tc = textCursor();
    // Keyword-specific value completion: replace everything typed after the
    // keyword (multi-word values such as "uniform (0 0 0)" included).
    if (m_valueCompletion && m_valueInsertStart >= 0 && m_valueInsertStart <= tc.position()) {
        const int end = tc.position();
        tc.setPosition(m_valueInsertStart);
        tc.setPosition(end, QTextCursor::KeepAnchor);
        tc.insertText(text);
        setTextCursor(tc);
        m_valueCompletion = false;
        m_valueInsertStart = -1;
        return;
    }
    int pos = tc.positionInBlock();
    QString line = tc.block().text();
    // Find start of the identifier being completed (letters, digits, _, ., -, #, $)
    int start = pos;
    while (start > 0) {
        QChar ch = line[start - 1];
        if (ch.isLetterOrNumber() || ch == '_' || ch == '.' || ch == '-' || ch == '#' || ch == '$')
            start--;
        else
            break;
    }
    tc.setPosition(tc.block().position() + start);
    tc.setPosition(tc.block().position() + pos, QTextCursor::KeepAnchor);
    tc.insertText(text);
    setTextCursor(tc);
}

CodeEditor::ValueContext CodeEditor::openFoamValueContext() const
{
    ValueContext ctx;
    if (!m_acOF)
        return ctx;
    if (m_language != FileLanguage::OpenFOAM && m_language != FileLanguage::Unknown)
        return ctx;
    const QTextCursor tc = textCursor();
    if (tc.hasSelection())
        return ctx;
    const QString line = tc.block().text();
    const int pos = qBound(0, tc.positionInBlock(), int(line.size()));
    const QString before = line.left(pos);
    if (before.contains(QStringLiteral("//")))
        return ctx;
    // Inside a /* ... */ block comment: reject when the last "/*" is unclosed.
    const QString docBefore = toPlainText().left(tc.position());
    if (docBefore.lastIndexOf(QStringLiteral("/*")) > docBefore.lastIndexOf(QStringLiteral("*/")))
        return ctx;

    // An OpenFOAM entry is "key value;" — the key is the first token of the
    // line, optionally followed by '='.  Everything after the first separator
    // up to the cursor is the value text (which may contain spaces, e.g.
    // "uniform (0 0 0)").
    int i = 0;
    while (i < before.size() && before.at(i).isSpace())
        ++i;
    if (i >= before.size())
        return ctx;
    const QChar first = before.at(i);
    if (first == QLatin1Char('#') || first == QLatin1Char('{') || first == QLatin1Char('}')
        || first == QLatin1Char('}') || first == QLatin1Char(';') || first == QLatin1Char('"'))
        return ctx;
    const int keyStart = i;
    while (i < before.size() && !before.at(i).isSpace() && before.at(i) != QLatin1Char('=')
           && before.at(i) != QLatin1Char(';') && before.at(i) != QLatin1Char('{')
           && before.at(i) != QLatin1Char('}')) {
        ++i;
    }
    const QString key = before.mid(keyStart, i - keyStart);
    static const QRegularExpression keyRe(QStringLiteral(R"(^[A-Za-z_][A-Za-z0-9_.\-(),]*$)"));
    if (key.isEmpty() || !keyRe.match(key).hasMatch())
        return ctx;
    const int keyEnd = i;
    while (i < before.size() && before.at(i).isSpace())
        ++i;
    if (i < before.size() && before.at(i) == QLatin1Char('=')) {
        ++i;
        while (i < before.size() && before.at(i).isSpace())
            ++i;
    }
    // Without a space or '=' after the key the user is still typing the key, so
    // the normal key completion must apply instead of value completion.
    if (i <= keyEnd)
        return ctx;
    const int valueStart = i;
    const QString typed = before.mid(valueStart);
    if (typed.contains(QLatin1Char(';')) || typed.contains(QLatin1Char('{'))
        || typed.contains(QLatin1Char('}'))) {
        return ctx;
    }
    ctx.active = true;
    ctx.keyword = key;
    ctx.prefix = typed;
    ctx.valueStart = valueStart;
    return ctx;
}

void CodeEditor::triggerCompletion(bool force)
{
    if (!m_completer || (!m_acCpp && !m_acPython && !m_acOF))
        return;

    const bool openFoamLike = (m_language == FileLanguage::OpenFOAM || m_language == FileLanguage::Unknown);
    m_completer->setFilterMode(openFoamLike ? Qt::MatchStartsWith : Qt::MatchContains);

    // Don't interrupt with a popup inside a line comment.
    {
        const QTextCursor tc = textCursor();
        const QString before = tc.block().text().left(tc.positionInBlock());
        if (before.contains(QStringLiteral("//"))) {
            m_completer->popup()->hide();
            return;
        }
    }

    // ── Keyword-specific settings: after "key " (or while typing its value)
    // list only the values/settings that the vscode-openfoam knowledge base
    // offers for that keyword in this file, e.g.
    //   controlDict:  writeControl → timeStep, runTime, adjustableRunTime, …
    //   U:            type         → fixedValue, zeroGradient, noSlip, …
    //   fvSchemes:    default      → steadyState, Euler, backward, …
    if (openFoamLike && m_acOF) {
        const ValueContext vc = openFoamValueContext();
        if (vc.active) {
            const QList<OFSuggestion> values = OFIntellisense::valuesForKeyword(m_filePath, vc.keyword);
            if (!values.isEmpty()) {
                m_valueCompletion = true;
                m_valueInsertStart = textCursor().block().position() + vc.valueStart;
                populateCompletionModel(values);
                m_completer->setFilterMode(Qt::MatchStartsWith);
                m_completer->setCompletionPrefix(vc.prefix);
                const int valueCount = m_completer->completionCount();
                if (valueCount <= 0
                    || (valueCount == 1
                        && m_completer->completionModel()->index(0, 0).data().toString() == vc.prefix)) {
                    m_completer->popup()->hide();
                    m_valueCompletion = false;
                    m_valueInsertStart = -1;
                    return;
                }
                const QFontMetricsF labelFm(WbTheme::monoFont(12));
                const QFontMetricsF detailFm(WbTheme::uiFont(10));
                double maxLabelW = 0.0;
                double maxDetailW = 0.0;
                const int sample = qMin(valueCount, 120);
                for (int i = 0; i < sample; ++i) {
                    const QModelIndex mi = m_completer->completionModel()->index(i, 0);
                    maxLabelW = qMax(maxLabelW, labelFm.horizontalAdvance(mi.data().toString()));
                    maxDetailW = qMax(maxDetailW, detailFm.horizontalAdvance(
                                                     mi.data(CompletionKindLabelRole).toString()));
                }
                QRect cr = cursorRect();
                cr.setWidth(qBound(360, int(maxLabelW + maxDetailW + 82.0), 680));
                m_completer->complete(cr);
                return;
            }
        }
    }
    m_valueCompletion = false;
    m_valueInsertStart = -1;

    const QString prefix = completionPrefix();
    // OpenFOAM dictionaries suggest from the first character (typing "b"
    // offers boundaryField, blocks, ...); other languages wait for two.
    const int minPrefix = (openFoamLike && m_acOF) ? 1 : 2;
    if (!force && prefix.length() < minPrefix) {
        m_completer->popup()->hide();
        return;
    }

    // ── C/C++ header completion after #include ──
    if (!openFoamLike) {
        QTextCursor tc = textCursor();
        tc.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
        const QString line = tc.selectedText();
        if (line.contains(QStringLiteral("#include"))) {
            const int pos = textCursor().positionInBlock();
            const int lt = line.indexOf(QLatin1Char('<'));
            const int qt = line.indexOf(QLatin1Char('"'));
            const int delimPos = (lt >= 0 && (qt < 0 || lt < qt)) ? lt : qt;
            if (delimPos >= 0 && pos > delimPos) {
                const QChar delim = line.at(delimPos);
                const QChar closeChar = (delim == QLatin1Char('<')) ? QLatin1Char('>') : QLatin1Char('"');
                const int closePos = line.indexOf(closeChar, delimPos + 1);
                if (!(closePos >= 0 && pos > closePos)) {
                    const QString typed = line.mid(delimPos + 1, pos - delimPos - 1).trimmed();
                    m_completer->setFilterMode(Qt::MatchContains);
                    QList<OFSuggestion> headerEntries;
                    const QStringList headers = headerFiles();
                    headerEntries.reserve(headers.size());
                    for (const QString &header : headers)
                        headerEntries.append(OFSuggestion{ header, QStringLiteral("header") });
                    populateCompletionModel(headerEntries);
                    m_completer->setCompletionPrefix(typed);
                    if (m_completer->completionCount() > 0) {
                        QRect cr = cursorRect();
                        cr.setWidth(380);
                        m_completer->complete(cr);
                    } else {
                        m_completer->popup()->hide();
                    }
                    return;
                }
            }
        }
    }

    // ── Keyword / value completion for the current dictionary ──
    const QList<OFSuggestion> entries = completionSuggestions();
    if (entries.isEmpty()) {
        m_completer->popup()->hide();
        return;
    }
    populateCompletionModel(entries);
    m_completer->setCompletionPrefix(prefix);

    const int count = m_completer->completionCount();
    if (count <= 0) {
        m_completer->popup()->hide();
        return;
    }
    // A single match identical to what is already typed adds no value.
    if (count == 1) {
        const QString only = m_completer->completionModel()->index(0, 0).data().toString();
        if (only == prefix) {
            m_completer->popup()->hide();
            return;
        }
    }

    // VS Code-like card: size to the widest matching label plus the kind tile
    // and right-hand kind word; cap so long identifiers never span the screen.
    const QFontMetricsF labelFm(WbTheme::monoFont(12));
    const QFontMetricsF detailFm(WbTheme::uiFont(10));
    double maxLabelW = 0.0;
    double maxDetailW = 0.0;
    const int sample = qMin(count, 80);
    for (int i = 0; i < sample; ++i) {
        const QModelIndex mi = m_completer->completionModel()->index(i, 0);
        const QString label = mi.data().toString();
        maxLabelW = qMax(maxLabelW, labelFm.horizontalAdvance(label));
        maxDetailW = qMax(maxDetailW, detailFm.horizontalAdvance(
                                         mi.data(CompletionKindLabelRole).toString()));
    }
    QRect cr = cursorRect();
    cr.setWidth(qBound(360, int(maxLabelW + maxDetailW + 82.0), 680));
    m_completer->complete(cr);
}

void CodeEditor::keyPressEvent(QKeyEvent *e)
{
    // Handle completer popup keys
    if (m_completer && m_completer->popup()->isVisible()) {
        switch (e->key()) {
        case Qt::Key_Enter:
        case Qt::Key_Return:
        case Qt::Key_Tab: {
            QString sel = m_completer->currentCompletion();
            if (!sel.isEmpty())
                insertCompletion(sel);
            m_completer->popup()->hide();
            return;
        }
        case Qt::Key_Escape:
            m_completer->popup()->hide();
            m_valueCompletion = false;
            m_valueInsertStart = -1;
            return;
        case Qt::Key_Space:
            // VS Code accepts the highlighted suggestion with Space.  For the
            // keyword-settings list this also commits multi-word values such
            // as "uniform (0 0 0)".
            if (m_valueCompletion) {
                const QString sel = m_completer->currentCompletion();
                if (!sel.isEmpty()) {
                    m_completer->popup()->hide();
                    insertCompletion(sel);
                    return;
                }
            }
            break;
        default:
            break;
        }
    }

    // Ctrl+Space: show suggestions for the current word on demand.
    if (e->key() == Qt::Key_Space && (e->modifiers() & Qt::ControlModifier)) {
        triggerCompletion(true);
        return;
    }

    // Space after a keyword in an OpenFOAM dictionary opens the selectable
    // settings for that keyword (from the vscode-openfoam knowledge base).
    if (e->key() == Qt::Key_Space && e->modifiers() == Qt::NoModifier
        && (m_language == FileLanguage::OpenFOAM || m_language == FileLanguage::Unknown)) {
        QPlainTextEdit::keyPressEvent(e);
        if (m_acOF) {
            const ValueContext vc = openFoamValueContext();
            if (vc.active && !OFIntellisense::valuesForKeyword(m_filePath, vc.keyword).isEmpty()) {
                triggerCompletion(true);
                return;
            }
        }
        if (m_completer)
            m_completer->popup()->hide();
        m_valueCompletion = false;
        m_valueInsertStart = -1;
        return;
    }

    // ── Auto-indent on Enter ──
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        && e->modifiers() == Qt::NoModifier) {
        handleAutoIndent(e);
        return;
    }

    // ── Brace completion: { + Enter → formatted block ──
    if (e->key() == Qt::Key_BraceLeft
        && e->modifiers() == Qt::NoModifier) {
        QTextCursor cursor_ = textCursor();
        QString trimmed = cursor_.block().text().trimmed();
        if (trimmed.isEmpty() || trimmed == QLatin1Char('{')) {
            handleBraceCompletion();
        } else {
            QPlainTextEdit::keyPressEvent(e);
        }
        return;
    }

    QPlainTextEdit::keyPressEvent(e);
    triggerCompletion(false);
}

void CodeEditor::setLanguage(FileLanguage lang)
{
    if (m_language == lang) return;
    m_language = lang;
    m_highlighter->setLanguage(lang);
    if (m_completer) {
        m_completer->setFilterMode((lang == FileLanguage::OpenFOAM || lang == FileLanguage::Unknown)
                                       ? Qt::MatchStartsWith
                                       : Qt::MatchContains);
    }
}

int CodeEditor::lineNumberAreaWidth() const
{
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) {
        max /= 10;
        ++digits;
    }
    // 8px padding on each side of the numbers + room for the 1px divider.
    int space = 17 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    return space;
}

void CodeEditor::updateLineNumberAreaWidth(int /* newBlockCount */)
{
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
    // Digit count (or the effective font width) may have changed: repaint the
    // whole gutter so right-aligned numbers and the divider stay in sync.
    if (m_lineNumberArea)
        m_lineNumberArea->update();
}

void CodeEditor::updateLineNumberArea(const QRect &rect, int dy)
{
    // A viewport scroll moves the current-line band in the gutter with the
    // text, so a plain scroll blit would leave the old band behind: repaint
    // the full gutter whenever dy != 0 (or the whole viewport changed).
    // Otherwise repaint the damaged strip, which also refreshes the divider.
    if (dy || rect.contains(viewport()->rect()))
        m_lineNumberArea->update();
    else
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());

    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth(0);
}

void CodeEditor::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);

    QRect cr = contentsRect();
    m_lineNumberArea->setGeometry(
        QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
    m_lineNumberArea->update();
}

void CodeEditor::highlightCurrentLine()
{
    QList<QTextEdit::ExtraSelection> extras;

    if (!isReadOnly()) {
        QTextEdit::ExtraSelection selection;
        const QColor lineColor("#F4F8FD"); // very light blue current-line band
        selection.format.setBackground(lineColor);
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = textCursor();
        selection.cursor.clearSelection();
        extras.append(selection);
    }

    // Bracket matching — check char before / at cursor
    QTextCursor tc = textCursor();
    if (!tc.hasSelection() && tc.atBlockEnd() == false) {
        // Check char before cursor and at cursor
        struct { int pos; QString text; } checks[] = {
            {tc.position() - 1, tc.block().text().mid(tc.positionInBlock() - 1, 1)},
            {tc.position(), tc.block().text().mid(tc.positionInBlock(), 1)},
        };
        for (const auto &chk : checks) {
            QChar c = chk.text.isEmpty() ? QChar() : chk.text[0];
            QChar open, close;
            if (c == '{' || c == '}')      { open = '{'; close = '}'; }
            else if (c == '(' || c == ')') { open = '('; close = ')'; }
            else if (c == '[' || c == ']') { open = '['; close = ']'; }
            else continue;

            bool isOpen = (c == open);
            int depth = 1;

            QTextCursor finder(document());
            finder.setPosition(chk.pos);
            QTextCursor match;
            while (true) {
                if (isOpen) {
                    if (!finder.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor))
                        break;
                } else {
                    if (!finder.movePosition(QTextCursor::PreviousCharacter, QTextCursor::KeepAnchor))
                        break;
                }
                QChar f = document()->characterAt(finder.selectionEnd() - 1);
                if (isOpen) { if (f == open) depth++; if (f == close) depth--; }
                else        { if (f == close) depth++; if (f == open) depth--; }
                if (depth == 0) { match = finder; break; }
            }
            if (match.isNull()) continue;

            QTextEdit::ExtraSelection sel;
            sel.format.setBackground(QColor("#D9E8FF")); // soft blue bracket match
            sel.cursor = tc; sel.cursor.clearSelection();
            sel.cursor.setPosition(chk.pos);
            sel.cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
            extras.append(sel);

            QTextEdit::ExtraSelection sel2;
            sel2.format.setBackground(QColor("#D9E8FF"));
            sel2.cursor = match;
            extras.append(sel2);
            break;
        }
    }

    setExtraSelections(extras);

    // The gutter mirrors the current line (soft #EEF5FE band + DemiBold
    // #2F5FA3 number), so repaint it whenever the cursor moves even though the
    // text viewport itself only needs the extra-selection refresh.
    if (m_lineNumberArea)
        m_lineNumberArea->update();
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent *event)
{
    // Gutter palette (soft light theme).
    static const QColor gutterBg("#FAFBFD");
    static const QColor divider("#E7ECF2");
    static const QColor numberText("#A6B2C2");
    static const QColor currentNumberText("#2F5FA3");
    static const QColor currentRowBg("#EEF5FE");

    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), gutterBg);

    const int gutterWidth = m_lineNumberArea->width();
    const int separatorX = gutterWidth - 1;   // 1px divider on the last column
    const int numberRight = separatorX - 8;   // right-align numbers, 8px gutter padding
    const int currentBlockNumber = textCursor().block().blockNumber();

    QFont normalNumberFont = font();
    normalNumberFont.setWeight(QFont::Normal);
    QFont currentNumberFont = font();
    currentNumberFont.setWeight(QFont::DemiBold);
    const int lineHeight = QFontMetrics(normalNumberFont).height();

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const bool isCurrent = (blockNumber == currentBlockNumber);
            if (isCurrent) {
                // Very light current-line band, stopping before the divider.
                painter.fillRect(0, top, separatorX, bottom - top, currentRowBg);
            }
            painter.setFont(isCurrent ? currentNumberFont : normalNumberFont);
            painter.setPen(isCurrent ? currentNumberText : numberText);
            painter.drawText(QRect(0, top, numberRight, lineHeight),
                             Qt::AlignRight | Qt::AlignVCenter,
                             QString::number(blockNumber + 1));
        }

        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }

    // 1px vertical divider between gutter and text, drawn after the rows so the
    // current-line band can never cover it; kept at width()-1 (inside gutter).
    painter.setPen(divider);
    painter.drawLine(separatorX, event->rect().top(),
                     separatorX, event->rect().bottom());
}
