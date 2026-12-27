#include "unciv/ui/components/fonts/DiacriticSupport.hpp"

#include "unciv/models/translations/Translations.hpp"
#include "unciv/screenreader/SpokenText.hpp"
#include "unciv/ui/components/fonts/FontRulesetIcons.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace unciv::ui::components::fonts {

namespace {

struct CodepointRange {
    std::uint16_t start;
    std::uint16_t end;
};

// Complete Unicode 15.1.0 BMP category tables matching Kotlin/JVM Char.category mapping:
//   Base: Lu, Ll, Lt, Lo, Lm, Nd, Nl, No
//   LeftJoiner: Mc, Mn, Me
//   Surrogate: Cs (0xD800..0xDFFF)
// Punctuation, currency, symbols, separators, and controls default to CharClass::None.
constexpr CodepointRange kUnicodeBaseRanges[] = {
    {0x0030U, 0x0039U}, {0x0041U, 0x005AU}, {0x0061U, 0x007AU}, {0x00AAU, 0x00AAU}, {0x00B2U, 0x00B3U},
    {0x00B5U, 0x00B5U}, {0x00B9U, 0x00BAU}, {0x00BCU, 0x00BEU}, {0x00C0U, 0x00D6U}, {0x00D8U, 0x00F6U},
    {0x00F8U, 0x02C1U}, {0x02C6U, 0x02D1U}, {0x02E0U, 0x02E4U}, {0x02ECU, 0x02ECU}, {0x02EEU, 0x02EEU},
    {0x0370U, 0x0374U}, {0x0376U, 0x0377U}, {0x037AU, 0x037DU}, {0x037FU, 0x037FU}, {0x0386U, 0x0386U},
    {0x0388U, 0x038AU}, {0x038CU, 0x038CU}, {0x038EU, 0x03A1U}, {0x03A3U, 0x03F5U}, {0x03F7U, 0x0481U},
    {0x048AU, 0x052FU}, {0x0531U, 0x0556U}, {0x0559U, 0x0559U}, {0x0560U, 0x0588U}, {0x05D0U, 0x05EAU},
    {0x05EFU, 0x05F2U}, {0x0620U, 0x064AU}, {0x0660U, 0x0669U}, {0x066EU, 0x066FU}, {0x0671U, 0x06D3U},
    {0x06D5U, 0x06D5U}, {0x06E5U, 0x06E6U}, {0x06EEU, 0x06FCU}, {0x06FFU, 0x06FFU}, {0x0710U, 0x0710U},
    {0x0712U, 0x072FU}, {0x074DU, 0x07A5U}, {0x07B1U, 0x07B1U}, {0x07C0U, 0x07EAU}, {0x07F4U, 0x07F5U},
    {0x07FAU, 0x07FAU}, {0x0800U, 0x0815U}, {0x081AU, 0x081AU}, {0x0824U, 0x0824U}, {0x0828U, 0x0828U},
    {0x0840U, 0x0858U}, {0x0860U, 0x086AU}, {0x0870U, 0x0887U}, {0x0889U, 0x088EU}, {0x08A0U, 0x08C9U},
    {0x0904U, 0x0939U}, {0x093DU, 0x093DU}, {0x0950U, 0x0950U}, {0x0958U, 0x0961U}, {0x0966U, 0x096FU},
    {0x0971U, 0x0980U}, {0x0985U, 0x098CU}, {0x098FU, 0x0990U}, {0x0993U, 0x09A8U}, {0x09AAU, 0x09B0U},
    {0x09B2U, 0x09B2U}, {0x09B6U, 0x09B9U}, {0x09BDU, 0x09BDU}, {0x09CEU, 0x09CEU}, {0x09DCU, 0x09DDU},
    {0x09DFU, 0x09E1U}, {0x09E6U, 0x09F1U}, {0x09F4U, 0x09F9U}, {0x09FCU, 0x09FCU}, {0x0A05U, 0x0A0AU},
    {0x0A0FU, 0x0A10U}, {0x0A13U, 0x0A28U}, {0x0A2AU, 0x0A30U}, {0x0A32U, 0x0A33U}, {0x0A35U, 0x0A36U},
    {0x0A38U, 0x0A39U}, {0x0A59U, 0x0A5CU}, {0x0A5EU, 0x0A5EU}, {0x0A66U, 0x0A6FU}, {0x0A72U, 0x0A74U},
    {0x0A85U, 0x0A8DU}, {0x0A8FU, 0x0A91U}, {0x0A93U, 0x0AA8U}, {0x0AAAU, 0x0AB0U}, {0x0AB2U, 0x0AB3U},
    {0x0AB5U, 0x0AB9U}, {0x0ABDU, 0x0ABDU}, {0x0AD0U, 0x0AD0U}, {0x0AE0U, 0x0AE1U}, {0x0AE6U, 0x0AEFU},
    {0x0AF9U, 0x0AF9U}, {0x0B05U, 0x0B0CU}, {0x0B0FU, 0x0B10U}, {0x0B13U, 0x0B28U}, {0x0B2AU, 0x0B30U},
    {0x0B32U, 0x0B33U}, {0x0B35U, 0x0B39U}, {0x0B3DU, 0x0B3DU}, {0x0B5CU, 0x0B5DU}, {0x0B5FU, 0x0B61U},
    {0x0B66U, 0x0B6FU}, {0x0B71U, 0x0B77U}, {0x0B83U, 0x0B83U}, {0x0B85U, 0x0B8AU}, {0x0B8EU, 0x0B90U},
    {0x0B92U, 0x0B95U}, {0x0B99U, 0x0B9AU}, {0x0B9CU, 0x0B9CU}, {0x0B9EU, 0x0B9FU}, {0x0BA3U, 0x0BA4U},
    {0x0BA8U, 0x0BAAU}, {0x0BAEU, 0x0BB9U}, {0x0BD0U, 0x0BD0U}, {0x0BE6U, 0x0BF2U}, {0x0C05U, 0x0C0CU},
    {0x0C0EU, 0x0C10U}, {0x0C12U, 0x0C28U}, {0x0C2AU, 0x0C39U}, {0x0C3DU, 0x0C3DU}, {0x0C58U, 0x0C5AU},
    {0x0C5DU, 0x0C5DU}, {0x0C60U, 0x0C61U}, {0x0C66U, 0x0C6FU}, {0x0C78U, 0x0C7EU}, {0x0C80U, 0x0C80U},
    {0x0C85U, 0x0C8CU}, {0x0C8EU, 0x0C90U}, {0x0C92U, 0x0CA8U}, {0x0CAAU, 0x0CB3U}, {0x0CB5U, 0x0CB9U},
    {0x0CBDU, 0x0CBDU}, {0x0CDDU, 0x0CDEU}, {0x0CE0U, 0x0CE1U}, {0x0CE6U, 0x0CEFU}, {0x0CF1U, 0x0CF2U},
    {0x0D04U, 0x0D0CU}, {0x0D0EU, 0x0D10U}, {0x0D12U, 0x0D3AU}, {0x0D3DU, 0x0D3DU}, {0x0D4EU, 0x0D4EU},
    {0x0D54U, 0x0D56U}, {0x0D58U, 0x0D61U}, {0x0D66U, 0x0D78U}, {0x0D7AU, 0x0D7FU}, {0x0D85U, 0x0D96U},
    {0x0D9AU, 0x0DB1U}, {0x0DB3U, 0x0DBBU}, {0x0DBDU, 0x0DBDU}, {0x0DC0U, 0x0DC6U}, {0x0DE6U, 0x0DEFU},
    {0x0E01U, 0x0E30U}, {0x0E32U, 0x0E33U}, {0x0E40U, 0x0E46U}, {0x0E50U, 0x0E59U}, {0x0E81U, 0x0E82U},
    {0x0E84U, 0x0E84U}, {0x0E86U, 0x0E8AU}, {0x0E8CU, 0x0EA3U}, {0x0EA5U, 0x0EA5U}, {0x0EA7U, 0x0EB0U},
    {0x0EB2U, 0x0EB3U}, {0x0EBDU, 0x0EBDU}, {0x0EC0U, 0x0EC4U}, {0x0EC6U, 0x0EC6U}, {0x0ED0U, 0x0ED9U},
    {0x0EDCU, 0x0EDFU}, {0x0F00U, 0x0F00U}, {0x0F20U, 0x0F33U}, {0x0F40U, 0x0F47U}, {0x0F49U, 0x0F6CU},
    {0x0F88U, 0x0F8CU}, {0x1000U, 0x102AU}, {0x103FU, 0x1049U}, {0x1050U, 0x1055U}, {0x105AU, 0x105DU},
    {0x1061U, 0x1061U}, {0x1065U, 0x1066U}, {0x106EU, 0x1070U}, {0x1075U, 0x1081U}, {0x108EU, 0x108EU},
    {0x1090U, 0x1099U}, {0x10A0U, 0x10C5U}, {0x10C7U, 0x10C7U}, {0x10CDU, 0x10CDU}, {0x10D0U, 0x10FAU},
    {0x10FCU, 0x1248U}, {0x124AU, 0x124DU}, {0x1250U, 0x1256U}, {0x1258U, 0x1258U}, {0x125AU, 0x125DU},
    {0x1260U, 0x1288U}, {0x128AU, 0x128DU}, {0x1290U, 0x12B0U}, {0x12B2U, 0x12B5U}, {0x12B8U, 0x12BEU},
    {0x12C0U, 0x12C0U}, {0x12C2U, 0x12C5U}, {0x12C8U, 0x12D6U}, {0x12D8U, 0x1310U}, {0x1312U, 0x1315U},
    {0x1318U, 0x135AU}, {0x1369U, 0x137CU}, {0x1380U, 0x138FU}, {0x13A0U, 0x13F5U}, {0x13F8U, 0x13FDU},
    {0x1401U, 0x166CU}, {0x166FU, 0x167FU}, {0x1681U, 0x169AU}, {0x16A0U, 0x16EAU}, {0x16EEU, 0x16F8U},
    {0x1700U, 0x1711U}, {0x171FU, 0x1731U}, {0x1740U, 0x1751U}, {0x1760U, 0x176CU}, {0x176EU, 0x1770U},
    {0x1780U, 0x17B3U}, {0x17D7U, 0x17D7U}, {0x17DCU, 0x17DCU}, {0x17E0U, 0x17E9U}, {0x17F0U, 0x17F9U},
    {0x1810U, 0x1819U}, {0x1820U, 0x1878U}, {0x1880U, 0x1884U}, {0x1887U, 0x18A8U}, {0x18AAU, 0x18AAU},
    {0x18B0U, 0x18F5U}, {0x1900U, 0x191EU}, {0x1946U, 0x196DU}, {0x1970U, 0x1974U}, {0x1980U, 0x19ABU},
    {0x19B0U, 0x19C9U}, {0x19D0U, 0x19DAU}, {0x1A00U, 0x1A16U}, {0x1A20U, 0x1A54U}, {0x1A80U, 0x1A89U},
    {0x1A90U, 0x1A99U}, {0x1AA7U, 0x1AA7U}, {0x1B05U, 0x1B33U}, {0x1B45U, 0x1B4CU}, {0x1B50U, 0x1B59U},
    {0x1B83U, 0x1BA0U}, {0x1BAEU, 0x1BE5U}, {0x1C00U, 0x1C23U}, {0x1C40U, 0x1C49U}, {0x1C4DU, 0x1C7DU},
    {0x1C80U, 0x1C88U}, {0x1C90U, 0x1CBAU}, {0x1CBDU, 0x1CBFU}, {0x1CE9U, 0x1CECU}, {0x1CEEU, 0x1CF3U},
    {0x1CF5U, 0x1CF6U}, {0x1CFAU, 0x1CFAU}, {0x1D00U, 0x1DBFU}, {0x1E00U, 0x1F15U}, {0x1F18U, 0x1F1DU},
    {0x1F20U, 0x1F45U}, {0x1F48U, 0x1F4DU}, {0x1F50U, 0x1F57U}, {0x1F59U, 0x1F59U}, {0x1F5BU, 0x1F5BU},
    {0x1F5DU, 0x1F5DU}, {0x1F5FU, 0x1F7DU}, {0x1F80U, 0x1FB4U}, {0x1FB6U, 0x1FBCU}, {0x1FBEU, 0x1FBEU},
    {0x1FC2U, 0x1FC4U}, {0x1FC6U, 0x1FCCU}, {0x1FD0U, 0x1FD3U}, {0x1FD6U, 0x1FDBU}, {0x1FE0U, 0x1FECU},
    {0x1FF2U, 0x1FF4U}, {0x1FF6U, 0x1FFCU}, {0x2070U, 0x2071U}, {0x2074U, 0x2079U}, {0x207FU, 0x2089U},
    {0x2090U, 0x209CU}, {0x2102U, 0x2102U}, {0x2107U, 0x2107U}, {0x210AU, 0x2113U}, {0x2115U, 0x2115U},
    {0x2119U, 0x211DU}, {0x2124U, 0x2124U}, {0x2126U, 0x2126U}, {0x2128U, 0x2128U}, {0x212AU, 0x212DU},
    {0x212FU, 0x2139U}, {0x213CU, 0x213FU}, {0x2145U, 0x2149U}, {0x214EU, 0x214EU}, {0x2150U, 0x2189U},
    {0x2460U, 0x249BU}, {0x24EAU, 0x24FFU}, {0x2776U, 0x2793U}, {0x2C00U, 0x2CE4U}, {0x2CEBU, 0x2CEEU},
    {0x2CF2U, 0x2CF3U}, {0x2CFDU, 0x2CFDU}, {0x2D00U, 0x2D25U}, {0x2D27U, 0x2D27U}, {0x2D2DU, 0x2D2DU},
    {0x2D30U, 0x2D67U}, {0x2D6FU, 0x2D6FU}, {0x2D80U, 0x2D96U}, {0x2DA0U, 0x2DA6U}, {0x2DA8U, 0x2DAEU},
    {0x2DB0U, 0x2DB6U}, {0x2DB8U, 0x2DBEU}, {0x2DC0U, 0x2DC6U}, {0x2DC8U, 0x2DCEU}, {0x2DD0U, 0x2DD6U},
    {0x2DD8U, 0x2DDEU}, {0x2E2FU, 0x2E2FU}, {0x3005U, 0x3007U}, {0x3021U, 0x3029U}, {0x3031U, 0x3035U},
    {0x3038U, 0x303CU}, {0x3041U, 0x3096U}, {0x309DU, 0x309FU}, {0x30A1U, 0x30FAU}, {0x30FCU, 0x30FFU},
    {0x3105U, 0x312FU}, {0x3131U, 0x318EU}, {0x3192U, 0x3195U}, {0x31A0U, 0x31BFU}, {0x31F0U, 0x31FFU},
    {0x3220U, 0x3229U}, {0x3248U, 0x324FU}, {0x3251U, 0x325FU}, {0x3280U, 0x3289U}, {0x32B1U, 0x32BFU},
    {0x3400U, 0x4DBFU}, {0x4E00U, 0xA48CU}, {0xA4D0U, 0xA4FDU}, {0xA500U, 0xA60CU}, {0xA610U, 0xA62BU},
    {0xA640U, 0xA66EU}, {0xA67FU, 0xA69DU}, {0xA6A0U, 0xA6EFU}, {0xA717U, 0xA71FU}, {0xA722U, 0xA788U},
    {0xA78BU, 0xA7CAU}, {0xA7D0U, 0xA7D1U}, {0xA7D3U, 0xA7D3U}, {0xA7D5U, 0xA7D9U}, {0xA7F2U, 0xA801U},
    {0xA803U, 0xA805U}, {0xA807U, 0xA80AU}, {0xA80CU, 0xA822U}, {0xA830U, 0xA835U}, {0xA840U, 0xA873U},
    {0xA882U, 0xA8B3U}, {0xA8D0U, 0xA8D9U}, {0xA8F2U, 0xA8F7U}, {0xA8FBU, 0xA8FBU}, {0xA8FDU, 0xA8FEU},
    {0xA900U, 0xA925U}, {0xA930U, 0xA946U}, {0xA960U, 0xA97CU}, {0xA984U, 0xA9B2U}, {0xA9CFU, 0xA9D9U},
    {0xA9E0U, 0xA9E4U}, {0xA9E6U, 0xA9FEU}, {0xAA00U, 0xAA28U}, {0xAA40U, 0xAA42U}, {0xAA44U, 0xAA4BU},
    {0xAA50U, 0xAA59U}, {0xAA60U, 0xAA76U}, {0xAA7AU, 0xAA7AU}, {0xAA7EU, 0xAAAFU}, {0xAAB1U, 0xAAB1U},
    {0xAAB5U, 0xAAB6U}, {0xAAB9U, 0xAABDU}, {0xAAC0U, 0xAAC0U}, {0xAAC2U, 0xAAC2U}, {0xAADBU, 0xAADDU},
    {0xAAE0U, 0xAAEAU}, {0xAAF2U, 0xAAF4U}, {0xAB01U, 0xAB06U}, {0xAB09U, 0xAB0EU}, {0xAB11U, 0xAB16U},
    {0xAB20U, 0xAB26U}, {0xAB28U, 0xAB2EU}, {0xAB30U, 0xAB5AU}, {0xAB5CU, 0xAB69U}, {0xAB70U, 0xABE2U},
    {0xABF0U, 0xABF9U}, {0xAC00U, 0xD7A3U}, {0xD7B0U, 0xD7C6U}, {0xD7CBU, 0xD7FBU}, {0xF900U, 0xFA6DU},
    {0xFA70U, 0xFAD9U}, {0xFB00U, 0xFB06U}, {0xFB13U, 0xFB17U}, {0xFB1DU, 0xFB1DU}, {0xFB1FU, 0xFB28U},
    {0xFB2AU, 0xFB36U}, {0xFB38U, 0xFB3CU}, {0xFB3EU, 0xFB3EU}, {0xFB40U, 0xFB41U}, {0xFB43U, 0xFB44U},
    {0xFB46U, 0xFBB1U}, {0xFBD3U, 0xFD3DU}, {0xFD50U, 0xFD8FU}, {0xFD92U, 0xFDC7U}, {0xFDF0U, 0xFDFBU},
    {0xFE70U, 0xFE74U}, {0xFE76U, 0xFEFCU}, {0xFF10U, 0xFF19U}, {0xFF21U, 0xFF3AU}, {0xFF41U, 0xFF5AU},
    {0xFF66U, 0xFFBEU}, {0xFFC2U, 0xFFC7U}, {0xFFCAU, 0xFFCFU}, {0xFFD2U, 0xFFD7U}, {0xFFDAU, 0xFFDCU}
};

constexpr CodepointRange kUnicodeCombiningMarkRanges[] = {
    {0x0300U, 0x036FU}, {0x0483U, 0x0489U}, {0x0591U, 0x05BDU}, {0x05BFU, 0x05BFU}, {0x05C1U, 0x05C2U},
    {0x05C4U, 0x05C5U}, {0x05C7U, 0x05C7U}, {0x0610U, 0x061AU}, {0x064BU, 0x065FU}, {0x0670U, 0x0670U},
    {0x06D6U, 0x06DCU}, {0x06DFU, 0x06E4U}, {0x06E7U, 0x06E8U}, {0x06EAU, 0x06EDU}, {0x0711U, 0x0711U},
    {0x0730U, 0x074AU}, {0x07A6U, 0x07B0U}, {0x07EBU, 0x07F3U}, {0x07FDU, 0x07FDU}, {0x0816U, 0x0819U},
    {0x081BU, 0x0823U}, {0x0825U, 0x0827U}, {0x0829U, 0x082DU}, {0x0859U, 0x085BU}, {0x0898U, 0x089FU},
    {0x08CAU, 0x08E1U}, {0x08E3U, 0x0903U}, {0x093AU, 0x093CU}, {0x093EU, 0x094FU}, {0x0951U, 0x0957U},
    {0x0962U, 0x0963U}, {0x0981U, 0x0983U}, {0x09BCU, 0x09BCU}, {0x09BEU, 0x09C4U}, {0x09C7U, 0x09C8U},
    {0x09CBU, 0x09CDU}, {0x09D7U, 0x09D7U}, {0x09E2U, 0x09E3U}, {0x09FEU, 0x09FEU}, {0x0A01U, 0x0A03U},
    {0x0A3CU, 0x0A3CU}, {0x0A3EU, 0x0A42U}, {0x0A47U, 0x0A48U}, {0x0A4BU, 0x0A4DU}, {0x0A51U, 0x0A51U},
    {0x0A70U, 0x0A71U}, {0x0A75U, 0x0A75U}, {0x0A81U, 0x0A83U}, {0x0ABCU, 0x0ABCU}, {0x0ABEU, 0x0AC5U},
    {0x0AC7U, 0x0AC9U}, {0x0ACBU, 0x0ACDU}, {0x0AE2U, 0x0AE3U}, {0x0AFAU, 0x0AFFU}, {0x0B01U, 0x0B03U},
    {0x0B3CU, 0x0B3CU}, {0x0B3EU, 0x0B44U}, {0x0B47U, 0x0B48U}, {0x0B4BU, 0x0B4DU}, {0x0B55U, 0x0B57U},
    {0x0B62U, 0x0B63U}, {0x0B82U, 0x0B82U}, {0x0BBEU, 0x0BC2U}, {0x0BC6U, 0x0BC8U}, {0x0BCAU, 0x0BCDU},
    {0x0BD7U, 0x0BD7U}, {0x0C00U, 0x0C04U}, {0x0C3CU, 0x0C3CU}, {0x0C3EU, 0x0C44U}, {0x0C46U, 0x0C48U},
    {0x0C4AU, 0x0C4DU}, {0x0C55U, 0x0C56U}, {0x0C62U, 0x0C63U}, {0x0C81U, 0x0C83U}, {0x0CBCU, 0x0CBCU},
    {0x0CBEU, 0x0CC4U}, {0x0CC6U, 0x0CC8U}, {0x0CCAU, 0x0CCDU}, {0x0CD5U, 0x0CD6U}, {0x0CE2U, 0x0CE3U},
    {0x0CF3U, 0x0CF3U}, {0x0D00U, 0x0D03U}, {0x0D3BU, 0x0D3CU}, {0x0D3EU, 0x0D44U}, {0x0D46U, 0x0D48U},
    {0x0D4AU, 0x0D4DU}, {0x0D57U, 0x0D57U}, {0x0D62U, 0x0D63U}, {0x0D81U, 0x0D83U}, {0x0DCAU, 0x0DCAU},
    {0x0DCFU, 0x0DD4U}, {0x0DD6U, 0x0DD6U}, {0x0DD8U, 0x0DDFU}, {0x0DF2U, 0x0DF3U}, {0x0E31U, 0x0E31U},
    {0x0E34U, 0x0E3AU}, {0x0E47U, 0x0E4EU}, {0x0EB1U, 0x0EB1U}, {0x0EB4U, 0x0EBCU}, {0x0EC8U, 0x0ECEU},
    {0x0F18U, 0x0F19U}, {0x0F35U, 0x0F35U}, {0x0F37U, 0x0F37U}, {0x0F39U, 0x0F39U}, {0x0F3EU, 0x0F3FU},
    {0x0F71U, 0x0F84U}, {0x0F86U, 0x0F87U}, {0x0F8DU, 0x0F97U}, {0x0F99U, 0x0FBCU}, {0x0FC6U, 0x0FC6U},
    {0x102BU, 0x103EU}, {0x1056U, 0x1059U}, {0x105EU, 0x1060U}, {0x1062U, 0x1064U}, {0x1067U, 0x106DU},
    {0x1071U, 0x1074U}, {0x1082U, 0x108DU}, {0x108FU, 0x108FU}, {0x109AU, 0x109DU}, {0x135DU, 0x135FU},
    {0x1712U, 0x1715U}, {0x1732U, 0x1734U}, {0x1752U, 0x1753U}, {0x1772U, 0x1773U}, {0x17B4U, 0x17D3U},
    {0x17DDU, 0x17DDU}, {0x180BU, 0x180DU}, {0x180FU, 0x180FU}, {0x1885U, 0x1886U}, {0x18A9U, 0x18A9U},
    {0x1920U, 0x192BU}, {0x1930U, 0x193BU}, {0x1A17U, 0x1A1BU}, {0x1A55U, 0x1A5EU}, {0x1A60U, 0x1A7CU},
    {0x1A7FU, 0x1A7FU}, {0x1AB0U, 0x1ACEU}, {0x1B00U, 0x1B04U}, {0x1B34U, 0x1B44U}, {0x1B6BU, 0x1B73U},
    {0x1B80U, 0x1B82U}, {0x1BA1U, 0x1BADU}, {0x1BE6U, 0x1BF3U}, {0x1C24U, 0x1C37U}, {0x1CD0U, 0x1CD2U},
    {0x1CD4U, 0x1CE8U}, {0x1CEDU, 0x1CEDU}, {0x1CF4U, 0x1CF4U}, {0x1CF7U, 0x1CF9U}, {0x1DC0U, 0x1DFFU},
    {0x20D0U, 0x20F0U}, {0x2CEFU, 0x2CF1U}, {0x2D7FU, 0x2D7FU}, {0x2DE0U, 0x2DFFU}, {0x302AU, 0x302FU},
    {0x3099U, 0x309AU}, {0xA66FU, 0xA672U}, {0xA674U, 0xA67DU}, {0xA69EU, 0xA69FU}, {0xA6F0U, 0xA6F1U},
    {0xA802U, 0xA802U}, {0xA806U, 0xA806U}, {0xA80BU, 0xA80BU}, {0xA823U, 0xA827U}, {0xA82CU, 0xA82CU},
    {0xA880U, 0xA881U}, {0xA8B4U, 0xA8C5U}, {0xA8E0U, 0xA8F1U}, {0xA8FFU, 0xA8FFU}, {0xA926U, 0xA92DU},
    {0xA947U, 0xA953U}, {0xA980U, 0xA983U}, {0xA9B3U, 0xA9C0U}, {0xA9E5U, 0xA9E5U}, {0xAA29U, 0xAA36U},
    {0xAA43U, 0xAA43U}, {0xAA4CU, 0xAA4DU}, {0xAA7BU, 0xAA7DU}, {0xAAB0U, 0xAAB0U}, {0xAAB2U, 0xAAB4U},
    {0xAAB7U, 0xAAB8U}, {0xAABEU, 0xAABFU}, {0xAAC1U, 0xAAC1U}, {0xAAEBU, 0xAAEFU}, {0xAAF5U, 0xAAF6U},
    {0xABE3U, 0xABEAU}, {0xABECU, 0xABEDU}, {0xFB1EU, 0xFB1EU}, {0xFE00U, 0xFE0FU}, {0xFE20U, 0xFE2FU}
};

template <std::size_t N>
bool inRanges(const CodepointRange (&ranges)[N], std::uint16_t cp) noexcept {
    std::size_t lo = 0;
    std::size_t hi = N;
    while (lo < hi) {
        const std::size_t mid = lo + (hi - lo) / 2U;
        if (cp < ranges[mid].start) {
            hi = mid;
        } else if (cp > ranges[mid].end) {
            lo = mid + 1U;
        } else {
            return true;
        }
    }
    return false;
}

constexpr bool isHighSurrogate(char16_t ch) noexcept {
    return ch >= static_cast<char16_t>(0xD800U) && ch <= static_cast<char16_t>(0xDBFFU);
}

constexpr bool isLowSurrogate(char16_t ch) noexcept {
    return ch >= static_cast<char16_t>(0xDC00U) && ch <= static_cast<char16_t>(0xDFFFU);
}

void appendUtf8Codepoint(std::string& out, char32_t cp) {
    if (cp < 0x80U) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800U) {
        out.push_back(static_cast<char>(0xC0U | ((cp >> 6) & 0x1FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp < 0x10000U) {
        out.push_back(static_cast<char>(0xE0U | ((cp >> 12) & 0x0FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0x10FFFFU) {
        out.push_back(static_cast<char>(0xF0U | ((cp >> 18) & 0x07U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
}

std::u16string utf8ToUtf16(std::string_view utf8) {
    std::u16string out;
    out.reserve(utf8.size());
    std::size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char b0 = static_cast<unsigned char>(utf8[i]);
        char32_t cp = 0;
        if (b0 < 0x80U) {
            cp = static_cast<char32_t>(b0);
            ++i;
        } else if ((b0 & 0xE0U) == 0xC0U && i + 1 < utf8.size() &&
                   (static_cast<unsigned char>(utf8[i + 1]) & 0xC0U) == 0x80U) {
            cp = (static_cast<char32_t>(b0 & 0x1FU) << 6) |
                 static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 1]) & 0x3FU);
            i += 2;
        } else if ((b0 & 0xF0U) == 0xE0U && i + 2 < utf8.size() &&
                   (static_cast<unsigned char>(utf8[i + 1]) & 0xC0U) == 0x80U &&
                   (static_cast<unsigned char>(utf8[i + 2]) & 0xC0U) == 0x80U) {
            cp = (static_cast<char32_t>(b0 & 0x0FU) << 12) |
                 (static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 1]) & 0x3FU) << 6) |
                 static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 2]) & 0x3FU);
            i += 3;
        } else if ((b0 & 0xF8U) == 0xF0U && i + 3 < utf8.size() &&
                   (static_cast<unsigned char>(utf8[i + 1]) & 0xC0U) == 0x80U &&
                   (static_cast<unsigned char>(utf8[i + 2]) & 0xC0U) == 0x80U &&
                   (static_cast<unsigned char>(utf8[i + 3]) & 0xC0U) == 0x80U) {
            cp = (static_cast<char32_t>(b0 & 0x07U) << 18) |
                 (static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 1]) & 0x3FU) << 12) |
                 (static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 2]) & 0x3FU) << 6) |
                 static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 3]) & 0x3FU);
            i += 4;
        } else {
            cp = static_cast<char32_t>(b0);
            ++i;
        }

        if (cp <= 0xFFFFU) {
            out.push_back(static_cast<char16_t>(cp));
        } else if (cp <= 0x10FFFFU) {
            const char32_t v = cp - 0x10000U;
            out.push_back(static_cast<char16_t>(0xD800U + (v >> 10)));
            out.push_back(static_cast<char16_t>(0xDC00U + (v & 0x3FFU)));
        }
    }
    return out;
}

std::string utf16ToUtf8(std::u16string_view utf16) {
    std::string out;
    out.reserve(utf16.size() * 2U);
    for (std::size_t i = 0; i < utf16.size(); ++i) {
        const char16_t u0 = utf16[i];
        if (isHighSurrogate(u0) && i + 1 < utf16.size() && isLowSurrogate(utf16[i + 1])) {
            const char32_t cp =
                0x10000U +
                ((static_cast<char32_t>(u0 - 0xD800U) << 10) |
                 static_cast<char32_t>(utf16[i + 1] - 0xDC00U));
            appendUtf8Codepoint(out, cp);
            ++i;
        } else {
            appendUtf8Codepoint(out, static_cast<char32_t>(u0));
        }
    }
    return out;
}

struct DiacriticStaticState {
    std::mutex mutex;
    std::uint16_t nextFreeDiacriticReplacementCodepoint = 63743U; // 0xF8FF
    std::unordered_map<char16_t, std::string> fakeAlphabet;
    std::unordered_map<std::u16string, char16_t> inverseMap;
};

DiacriticStaticState& staticState() {
    static DiacriticStaticState state;
    return state;
}

} // namespace

struct DiacriticSupport::LineData {
    DiacriticSupport& owner;
    std::u16string output;
    std::u16string accumulator;
    char16_t waitingHighSurrogate = static_cast<char16_t>(0);

    LineData(DiacriticSupport& ownerRef, std::size_t capacity) : owner(ownerRef) {
        output.reserve(capacity);
        accumulator.reserve(9); // Can hold up to ~9 UTF-16 code units in Indic clusters
    }

    bool expectsJoin() const noexcept {
        return !accumulator.empty() &&
               charClassExpectsRightJoin(owner.getCharClass(accumulator.back()));
    }

    void flush() {
        if (accumulator.size() <= 1U) {
            output.append(accumulator);
        } else {
            output.push_back(owner.getReplacementChar(accumulator));
        }
        accumulator.clear();
    }

    void forbidWaitingHighSurrogate() const {
        if (waitingHighSurrogate != static_cast<char16_t>(0)) {
            throw std::invalid_argument("Invalid Unicode: High surrogate without low surrogate");
        }
    }

    void accumulate(char16_t ch) {
        forbidWaitingHighSurrogate();
        accumulator.push_back(ch);
    }

    void flushAccumulate(char16_t ch) {
        forbidWaitingHighSurrogate();
        if (!expectsJoin()) {
            flush();
        }
        accumulator.push_back(ch);
    }

    void flushAppend(char16_t ch) {
        forbidWaitingHighSurrogate();
        flush();
        output.push_back(ch);
    }

    void surrogate(char16_t ch) {
        if (isHighSurrogate(ch)) {
            forbidWaitingHighSurrogate();
            waitingHighSurrogate = ch;
        } else {
            if (waitingHighSurrogate == static_cast<char16_t>(0)) {
                throw std::invalid_argument("Invalid Unicode: Low surrogate without high surrogate");
            }
            if (!expectsJoin()) {
                flush();
            }
            accumulator.push_back(waitingHighSurrogate);
            accumulator.push_back(ch);
            waitingHighSurrogate = static_cast<char16_t>(0);
        }
    }

    std::string result() {
        flush();
        return utf16ToUtf8(output);
    }
};

bool DiacriticSupport::charClassExpectsRightJoin(CharClass cls) noexcept {
    return cls == CharClass::RightJoiner || cls == CharClass::LeftRightJoiner;
}

DiacriticSupport::CharClass DiacriticSupport::classifyUnicodeCategory(char16_t ch) noexcept {
    const std::uint16_t cp = static_cast<std::uint16_t>(ch);
    if (cp >= 0xD800U && cp <= 0xDFFFU) {
        return CharClass::Surrogate;
    }
    if (inRanges(kUnicodeCombiningMarkRanges, cp)) {
        return CharClass::LeftJoiner;
    }
    if (inRanges(kUnicodeBaseRanges, cp)) {
        return CharClass::Base;
    }
    return CharClass::None;
}

std::u16string DiacriticSupport::parseDiacriticEntry(const std::string* rawEntry) {
    if (rawEntry == nullptr || rawEntry->empty()) {
        return {};
    }

    // Mirrors regex `^"?(.*?)"?(?:\s*#.*)?$` in Kotlin DiacriticSupport.kt.
    std::string_view sv = *rawEntry;
    if (const std::size_t hashPos = sv.find('#'); hashPos != std::string_view::npos) {
        sv = sv.substr(0, hashPos);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
            sv.remove_suffix(1);
        }
    }
    if (!sv.empty() && sv.front() == '"') {
        sv.remove_prefix(1);
    }
    if (!sv.empty() && sv.back() == '"') {
        sv.remove_suffix(1);
    }

    std::vector<std::string> tokens;
    std::size_t pos = 0;
    while (pos < sv.size()) {
        while (pos < sv.size() && sv[pos] == ' ') {
            ++pos;
        }
        const std::size_t start = pos;
        while (pos < sv.size() && sv[pos] != ' ') {
            ++pos;
        }
        if (pos > start) {
            tokens.emplace_back(sv.substr(start, pos - start));
        }
    }

    std::u16string result;
    for (std::size_t idx = 0; idx < tokens.size(); ++idx) {
        const std::string& token = tokens[idx];
        const std::u16string tokenUtf16 = utf8ToUtf16(token);
        if (tokenUtf16.size() == 1U) {
            result.append(tokenUtf16);
        } else if (gdx::str::startsWith(token, "u+", /*ignoreCase=*/true)) {
            const std::string hexPart = token.substr(2);
            if (hexPart.empty()) {
                throw std::invalid_argument("Invalid diacritic definition: \"" + token +
                                            "\" is not a single character or unicode codepoint notation");
            }
            std::size_t parsedLen = 0;
            unsigned long code = 0;
            try {
                code = std::stoul(hexPart, &parsedLen, 16);
            } catch (...) {
                throw std::invalid_argument("Invalid diacritic definition: \"" + token +
                                            "\" is not a single character or unicode codepoint notation");
            }
            if (parsedLen != hexPart.size()) {
                throw std::invalid_argument("Invalid diacritic definition: \"" + token +
                                            "\" is not a single character or unicode codepoint notation");
            }
            result.push_back(static_cast<char16_t>(code));
        } else if (tokens.size() == 1U) {
            result.append(tokenUtf16);
        } else {
            throw std::invalid_argument("Invalid diacritic definition: \"" + token +
                                        "\" is not a single character or unicode codepoint notation");
        }
    }
    return result;
}

DiacriticSupport::DiacriticSupport(bool enabled,
                                   CharRange range,
                                   std::string_view leftDiacritics,
                                   std::string_view rightDiacritics,
                                   std::string_view joinerDiacritics)
    : enabled_(enabled) {
    if (!enabled_) {
        return;
    }

    const std::uint32_t rangeStart =
        static_cast<std::uint32_t>(range.isEmpty() ? defaultRangeStart : range.first);
    const std::uint32_t rangeEnd =
        static_cast<std::uint32_t>(range.isEmpty() ? defaultRangeEnd : range.last);
    for (std::uint32_t code = rangeStart; code <= rangeEnd; ++code) {
        const char16_t ch = static_cast<char16_t>(code);
        const CharClass cls = classifyUnicodeCategory(ch);
        if (cls != CharClass::None) {
            charClassMap_[ch] = cls;
        }
    }

    for (const char16_t ch : utf8ToUtf16(leftDiacritics)) {
        charClassMap_[ch] = CharClass::LeftJoiner;
    }
    for (const char16_t ch : utf8ToUtf16(rightDiacritics)) {
        charClassMap_[ch] = CharClass::RightJoiner;
    }
    for (const char16_t ch : utf8ToUtf16(joinerDiacritics)) {
        charClassMap_[ch] = CharClass::LeftRightJoiner;
    }
}

DiacriticSupport DiacriticSupport::create(
    const gdx::OrderedMap<std::string, std::string>& translations) {
    const std::u16string enableU16 =
        parseDiacriticEntry(translations.getPtr(TranslationKeys::enable));
    const bool enable = utf16ToUtf8(enableU16) == "true";

    const std::u16string rangeStart =
        parseDiacriticEntry(translations.getPtr(TranslationKeys::rangeStart));
    const std::u16string rangeEnd =
        parseDiacriticEntry(translations.getPtr(TranslationKeys::rangeEnd));

    CharRange range = CharRange::empty();
    if (!rangeStart.empty() && !rangeEnd.empty()) {
        const char16_t minChar = *std::min_element(rangeStart.begin(), rangeStart.end());
        const char16_t maxChar = *std::max_element(rangeEnd.begin(), rangeEnd.end());
        range = CharRange(minChar, maxChar);
    }

    const std::string leftDiacritics =
        utf16ToUtf8(parseDiacriticEntry(translations.getPtr(TranslationKeys::left)));
    const std::string rightDiacritics =
        utf16ToUtf8(parseDiacriticEntry(translations.getPtr(TranslationKeys::right)));
    const std::string joinerDiacritics =
        utf16ToUtf8(parseDiacriticEntry(translations.getPtr(TranslationKeys::joiner)));

    return DiacriticSupport(enable, range, leftDiacritics, rightDiacritics, joinerDiacritics);
}

DiacriticSupport DiacriticSupport::create(
    const std::unordered_map<std::string, std::string>& translations) {
    gdx::OrderedMap<std::string, std::string> ordered;
    for (const auto& [key, val] : translations) {
        ordered.insertOrAssign(key, val);
    }
    return create(ordered);
}

void DiacriticSupport::reset() {
    auto& st = staticState();
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        st.fakeAlphabet.clear();
    }
    freeTranslationData();
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        st.nextFreeDiacriticReplacementCodepoint = startingReplacementCodepoint;
    }
}

std::string DiacriticSupport::getStringFor(char16_t ch) {
    auto& st = staticState();
    std::lock_guard<std::mutex> lock(st.mutex);
    const auto it = st.fakeAlphabet.find(ch);
    if (it != st.fakeAlphabet.end()) {
        return it->second;
    }
    std::string out;
    appendUtf8Codepoint(out, static_cast<char32_t>(ch));
    return out;
}

std::string DiacriticSupport::getStringFor(char32_t codepoint) {
    if (codepoint <= 0xFFFFU) {
        return getStringFor(static_cast<char16_t>(codepoint));
    }
    std::string out;
    appendUtf8Codepoint(out, codepoint);
    return out;
}

void DiacriticSupport::freeTranslationData() {
    std::map<std::size_t, std::string> firstExampleByLength;
    {
        auto& st = staticState();
        std::lock_guard<std::mutex> lock(st.mutex);
        for (const auto& [joinedU16, repl] : st.inverseMap) {
            (void)repl;
            const std::size_t len = joinedU16.size();
            if (firstExampleByLength.find(len) == firstExampleByLength.end()) {
                firstExampleByLength.emplace(len, utf16ToUtf8(joinedU16));
            }
        }
        st.inverseMap.clear();
    }

    for (const auto& [length, example] : firstExampleByLength) {
        utils::Log::debug("Length %d - example %s", static_cast<int>(length), example);
    }
}

char16_t DiacriticSupport::getCurrentFreeCode() {
    auto& st = staticState();
    std::lock_guard<std::mutex> lock(st.mutex);
    return static_cast<char16_t>(st.nextFreeDiacriticReplacementCodepoint);
}

bool DiacriticSupport::isEmpty() {
    auto& st = staticState();
    std::lock_guard<std::mutex> lock(st.mutex);
    return st.fakeAlphabet.empty();
}

void DiacriticSupport::registerRuntimeHooks() {
    models::translations::Translations::DiacriticHooks hooks;
    hooks.reset = []() {
        DiacriticSupport::reset();
    };
    hooks.createRemapper =
        [](const gdx::OrderedMap<std::string, std::string>& languageTranslations)
            -> models::translations::Translations::DiacriticHooks::RemapFn {
        auto support = std::make_shared<DiacriticSupport>(
            DiacriticSupport::create(languageTranslations));
        if (!support->isEnabled()) {
            return nullptr;
        }
        return [support](const std::string& value) {
            return support->remapDiacritics(value);
        };
    };
    hooks.freeTranslationData = []() {
        DiacriticSupport::freeTranslationData();
    };
    models::translations::Translations::setDiacriticHooks(std::move(hooks));

    screenreader::SpokenText::setDiacriticSupport(
        []() { return DiacriticSupport::isEmpty(); },
        [](char32_t cp) { return DiacriticSupport::getStringFor(cp); });
}

std::unordered_set<std::string> DiacriticSupport::getKnownCombinations() const {
    auto& st = staticState();
    std::lock_guard<std::mutex> lock(st.mutex);
    std::unordered_set<std::string> out;
    out.reserve(st.inverseMap.size());
    for (const auto& [joinedU16, repl] : st.inverseMap) {
        (void)repl;
        out.insert(utf16ToUtf8(joinedU16));
    }
    return out;
}

DiacriticSupport::CharClass DiacriticSupport::getCharClass(char16_t ch) const noexcept {
    const auto it = charClassMap_.find(ch);
    return it != charClassMap_.end() ? it->second : CharClass::None;
}

char16_t DiacriticSupport::getReplacementChar(const std::u16string& joined) {
    auto& st = staticState();
    std::lock_guard<std::mutex> lock(st.mutex);
    const auto it = st.inverseMap.find(joined);
    if (it != st.inverseMap.end()) {
        return it->second;
    }

    const char16_t ch = static_cast<char16_t>(st.nextFreeDiacriticReplacementCodepoint);
    --st.nextFreeDiacriticReplacementCodepoint;
    if (static_cast<std::uint32_t>(st.nextFreeDiacriticReplacementCodepoint) <
        static_cast<std::uint32_t>(FontRulesetIcons::UNUSED_CHARACTER_CODES_START)) {
        throw std::logic_error("DiacriticsSupport has exhausted the Unicode private use area");
    }
    st.fakeAlphabet[ch] = utf16ToUtf8(joined);
    st.inverseMap[joined] = ch;
    return ch;
}

char16_t DiacriticSupport::createReplacementChar(const std::u16string& joined) {
    return getReplacementChar(joined);
}

void DiacriticSupport::processChar(CharClass cls, LineData& data, char16_t ch) {
    switch (cls) {
        case CharClass::None:
            data.flushAppend(ch);
            break;
        case CharClass::Base:
            data.flushAccumulate(ch);
            break;
        case CharClass::LeftJoiner:
            data.accumulate(ch);
            break;
        case CharClass::RightJoiner:
            data.flushAccumulate(ch);
            break;
        case CharClass::LeftRightJoiner:
            data.accumulate(ch);
            break;
        case CharClass::Surrogate:
            data.surrogate(ch);
            break;
    }
}

std::string DiacriticSupport::remapDiacritics(std::string_view value) {
    if (!enabled_) {
        throw std::logic_error("DiacriticSupport not set up properly for translation processing");
    }

    const std::u16string utf16Value = utf8ToUtf16(value);
    LineData data(*this, utf16Value.size());
    for (const char16_t ch : utf16Value) {
        processChar(getCharClass(ch), data, ch);
    }
    return data.result();
}

} // namespace unciv::ui::components::fonts
