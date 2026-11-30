import asyncio
import random
import discord
from discord.ext import commands
from colorama import init, Fore

init(autoreset=True)

TOKEN = ' '   #ใส่โทเค้นบอท
LOG_CHANNEL_ID = '1576054429021372598'  #ห้องแสดงผล
DISCORD_LINK = "https://discord.gg/2nr6HGkMMU"  #ใส่เซิพเวอร์ตัวเอง

# ===== ปรับความแรง =====
BURST = 100          
DELAY = 0.35         

intents = discord.Intents.default()
intents.message_content = True
intents.guilds = True

class Gamball(commands.Bot):
    async def setup_hook(self):
        await self.tree.sync()
        print(f"{Fore.GREEN}✅ Gamball synced — Heavy Edition Ready")

bot = Gamball(command_prefix="!", intents=intents)

# ===== PAYLOAD POOLS =====

EMOJIS = ["😍","😀","🤐","🥵","😐","😨","😱","🙁","😲","😣","😿","😭","😟","😋","😠","🤨",
    "🤭","🤥","🙀","😁","🤡","😷","🙃","😳","☹️","😶","🙄","😪","😌","🤧","🤩","😊",
    "😹","😾","😢","😑","😜","😇","🤯","😉","😆","💀","😸","😖","🤢","😏","🤬","😅",
    "😛","😗","🤤","😄","😚","😈","🤒","🤑","🤓","🤮","😵","👹","🤕","🙂","😎","😤"]

# อัปเกรดคำด่าให้หนักขึ้น ยาวขึ้น และแทงใจขึ้น
HEAVY_INSULTS = [
    "พวกมึงแม่งไร้น้ำยา สันดานกากชิบหาย เก่งแต่ในดิส พอเจอของจริงหางจุกตูดกันหมดไอ้พวกขี้ข้า",
    "ดิสเหี้ยอะไรวะ มีแต่พวกปัญญาอ่อน กินข้าวเปล่าไม่คิดหน้าคิดหลัง เอาแต่รุมแบนคนอื่น ไม่มีอะไรดีเลยสักอย่าง",
    "กูยืนยันเลยว่าพวกมึงแม่งไม่มีใครหลุดพ้นจากความกากไปได้หรอก ดิสระดับล่างสุดของสังคมแบบนี้ อยู่ไปก็ไม่เจริญ",
    "ไอ้พวกขยะสังคม แอดมินกูก็ไม่มีน้ำยา เด็กในดิสก็กระจอก ใครจะกล้ามาเถียงกูก็ลองดู กูจะด่าให้ไม่เหลือชิ้นดี",
    "ไอ้พวกหมาหมู่ กล้าด่าคนอื่นแต่ไม่กล้าสู้หน้าจริง เสือกมีอยู่แต่ในจอ อกสั่นขี้เยี่ยวเล็ดกันหมดละสิ",
    "กูไม่รู้ว่าพวกมึงเอาความมั่นหน้ามาจากไหน ไร้ความสามารถขนาดนี้ ยังจะไปดิสี้ดิสั้น สันดานแม่งโคตรน่าขยะแขยง",
    "เออ กูยอมรับเลยว่าดิสพวกมึงแม่งรวมตัวกันได้ลงตัวที่สุด ลงตัวในความกาก ลงตัวในความโง่ ไร้ค่าไปทั้งดิส",
    "กูไม่เคยเห็นดิสไหนที่ไร้ทิศทางเท่านี้มาก่อนเลย สมาชิกในดิสแม่งก็ไม่มีใครมีประโยชน์ สู้กูเอาเท้าเขี่ยกูก็ไม่สู้",
    "ไอ้พวกเด็กเปรต แอดมินก็โง่ สมาชิกก็กาก มึงควรจะเอาดิสนี้ไปทิ้งถังขยะ เปิดมาให้คนอื่นเขาหัวเราะเยาะเล่น",
    "พวกกากสันดานหมา ลองออกมาสู้กันแบบตัวต่อตัว ใครจะแน่จริงก็ลองดู กูจะบี้ให้แบนราบทั้งดิสเลยไอ้พวกเวร",
    "กูแค่มาแวะดูดิสลาวๆ โนเนมของมึงแป๊บเดียว กูยังรู้สึกเสียเวลาชีวิตเลย ไร้ซึ่งคุณภาพและไร้ค่าสิ้นดี",
    "ไอ้พวกผีเน่ากับโลงผุ อยู่กันไปก็ไม่เจริญ สมาชิกก็ชุ่ย แอดมินก็ห่วยแตก ดิสแม่งมีแต่ขี้เกลือกกลั้ว",
    "มึงเป็นคนไทยแท้ๆ ใช่ไหม ทำไมสันดานแม่งโคตรเหมือนไอ้พวกขยะข้างถนน พิมพ์ตอบกลับมาก็ไม่กล้า กลัวกูหรือไง",
    "กูไม่ได้มาด่าพวกมึงนะ กูแค่มาบอกความจริง พวกมึงแม่งกากสัสๆ ไม่มีอะไรดีเลย ควรจะปิดดิสแล้วไปนอนซะ",
    "ดิสระดับนี้ เอาหมาแถวบ้านกูมาพิมพ์ตอบยังดูมีสมองมากกว่าพวกมึงเลย รู้ตัวบ้างไหมว่าตัวเองไร้น้ำยาขนาดไหน",
    "ไอ้พวกไร้ spine กล้าทำไม่กล้ารับ งอแงเป็นเด็กน้อย บอกตามตรงเลยนะ พวกมึงแม่งน่าอายที่สุดในชีวิตกู"
]

# อัปเกรดภาษาเขมรให้ด่าหนักและยาวขึ้น
KHMER_TEXT = [
    "ពួកឯងជាមនុស្សល្ងង់ខ្លៅ គ្មានតម្លៃ និងគ្មានប្រយោជន៍អ្វីទាំងអស់។ ការនៅក្នុង Discord នេះគឺគ្រាន់តែជាការបំផ្លាញពេលវេលាដ៏មានតម្លៃរបស់ពួកឯងប៉ុណ្ណោះ។ ពួកឯងគួរតែដឹងខ្លួន និងទៅលាក់ខ្លួននៅកន្លែងណាដែលគេមិនឃើញ។",
    "យើងស្អប់ពួកឯងទាំងអស់គ្នា! ពួកឯងគឺជាការអាម៉ាស់របស់សង្គម។ អ្នកទាំងអស់គ្នានៅទីនេះ គ្មាននរណាម្នាក់មានសមត្ថភាពអ្វីទាំងអស់។ ពួកឯងគ្រាន់តែជាក្រុមមនុស្សខ្សោយ ដែលចូលចិត្តរស់នៅក្នុងភាពអាម៉ាស់ប៉ុណ្ណោះ។",
    "ចូរទៅក្រាបនៅជើងខ្ញុំឥឡូវនេះ ពួកអាមនុស្សអាក្រក់! ពួកឯងគ្មានសិទ្ធិនិយាយអ្វីទាំងអស់នៅក្នុងរណ្តៅរបស់ពួកឯង។ សេវ៉ានេះត្រូវបានបំផ្លាញដោយពួកយើងហើយ ហើយពួកឯងគ្មានផ្លូវរត់គេចឡើយ។",
    "ពួកខ្មែរក្រហមបានបាញ់សម្លាប់អ្នកប្រើប្រាស់ Discord ល្ងង់ទាំងនេះហើយ។ អ្នកទាំងអស់គ្នាគឺជាសត្វល្អិតដែលគួរតែត្រូវកំចាត់ចោល។ ហាក់ដូចជាពួកឯងមិនដឹងខ្លួនសោះថា ពួកឯងកំពុងតែឈរលើដីរបស់យើង។",
    "អ្នកទាំងអស់គ្នាគឺជាមនុស្សដែលគ្មានតម្លៃ និងគ្មានកិត្តិយស។ ពួកឯងគួរតែអៀនខ្មាស់ចំពោះខ្លួនឯង ដែលបានបង្កើតសហគមន៍ដ៏គួរឲ្យខ្ពើមរអើមបែបនេះ។ ការនៅទីនេះគឺគ្រាន់តែជាការបញ្ជាក់ថា ពួកឯងគឺជាកំហុសរបស់សង្គម។"
]

SPECIAL_SYMBOLS = ["█▀█ █▀█ █▀█","███ █▄█ █▀▄","■□■▓▒░","⚡⚡⚡⚡⚡⚡","💥🔥💥🔥💥",
    "💀☠️💀☠️💀","💢💢💢💢💢","👊🤛🤜👊🤛","💣🧨💣🧨💣","⚰️🪦⚰️🪦⚰️"]

GLITCH_WORDS = ["D̸I̸S̸C̸O̸R̸D̸","C̸R̸A̸S̸H̸E̸D̸","H̸A̸C̸K̸E̸D̸","B̸Y̸","G̸A̸M̸B̸A̸L̸L̸"]

# ===== LOG =====
async def send_log(interaction, label, extra=None):
    try:
        ch = bot.get_channel(LOG_CHANNEL_ID) or await bot.fetch_channel(LOG_CHANNEL_ID)
        if not ch: return
        embed = discord.Embed(title="⚡ Gamball — Heavy Edition Executed",
            color=discord.Color.from_rgb(180, 0, 0),
            timestamp=discord.utils.utcnow())
        embed.set_author(name=str(interaction.user), icon_url=interaction.user.display_avatar.url)
        embed.add_field(name="Command", value=f"`/{interaction.command.name}`", inline=True)
        embed.add_field(name="Label", value=label, inline=True)
        embed.add_field(name="User", value=f"{interaction.user.mention}\n`{interaction.user.id}`", inline=False)
        if extra:
            embed.add_field(name="Detail", value=f"```{extra[:1000]}```", inline=False)
        await ch.send(embed=embed)
    except Exception as e:
        print(f"{Fore.YELLOW}log: {e}")

# ===== CORE: ยิงเข้าแชทผ่าน Interaction Webhook =====
async def deliver(interaction: discord.Interaction, payload_fn, label: str):
    await interaction.response.defer(ephemeral=True)
    bot.loop.create_task(send_log(interaction, label))
    
    sent, failed = 0, 0
    webhook = interaction.followup
    
    for _ in range(BURST):
        try:
            content = payload_fn() if callable(payload_fn) else payload_fn
            await webhook.send(content, username="Gamball", avatar_url=bot.user.display_avatar.url, wait=False)
            sent += 1
        except discord.HTTPException as e:
            failed += 1
            if e.status == 429:
                await asyncio.sleep(getattr(e, "retry_after", 1.0))
            elif e.status in (403, 404):
                break
        except Exception:
            failed += 1
        await asyncio.sleep(DELAY)

    try:
        await interaction.followup.send(
            f"🔥 **Gamball** — `{label}`\n> ส่งสำเร็จ: `{sent}` / ล้มเหลว: `{failed}`",
            ephemeral=True)
    except Exception:
        pass

# ===== EVENT =====
@bot.event
async def on_ready():
    print(f"{Fore.GREEN}✅ {bot.user} online — Gamball Heavy Edition ready")

# ==================== 10 COMMANDS ====================

@bot.tree.command(name="help", description="📖 ดูคำสั่งทั้งหมดของ Gamball")
async def cmd_help(interaction: discord.Interaction):
    embed = discord.Embed(title="🔥 Gamball — Heavy Edition",
        description="10 คำสั่ง จัดหนัก จัดเต็ม (100 ข้อความ/คำสั่ง)",
        color=discord.Color.from_rgb(180, 0, 0))
    for name, desc in [
        ("💥 `burst`", "ยิงอิโมจิรัว"),
        ("✍️ `say`", "ยิงข้อความที่กำหนด"),
        ("🤬 `rage`", "สแปมคำด่าหนักๆ ตัวใหญ่ๆ (ใหม่!)"),
        ("🔗 `invite`", "ยิงลิงก์ดิสของเรา"),
        ("🇰🇭 `khmer`", "ยิงข้อความเขมรด่าหนักๆ (ใหม่!)"),
        ("📢 `bold`", "ยิงประกาศตัวหนาขนาดใหญ่ #"),
        ("☠️ `glitch`", "ยิงข้อความกลิตช์ปีศาจ"),
        ("👑 `threat`", "ยิงคำขู่ยึดเซิร์ฟเวอร์"),
        ("🕶️ `spoiler`", "ยิงข้อความซ่อนสปอยล์"),
        ("⚡ `nuke`", "ทำลายล้างสูงสุด — รวมทุกอย่าง"),
    ]:
        embed.add_field(name=name, value=desc, inline=False)
    embed.set_footer(text="Gamball • Powered by APEXON")
    await interaction.response.send_message(embed=embed, ephemeral=True)

@bot.tree.command(name="burst", description="💥 ยิงอิโมจิรัว")
async def cmd_burst(interaction: discord.Interaction):
    await deliver(interaction, lambda: "".join(random.sample(EMOJIS, 30)), "emoji burst")

@bot.tree.command(name="say", description="✍️ ยิงข้อความที่กำหนด")
async def cmd_say(interaction: discord.Interaction, message: str):
    await deliver(interaction, message, f"say: {message[:60]}")

# อัปเดต: ใส่ # ให้ตัวใหญ่ และยืดความยาว
@bot.tree.command(name="rage", description="🤬 สแปมคำด่าหนักๆ ตัวใหญ่ๆ")
async def cmd_rage(interaction: discord.Interaction):
    def payload():
        # สุ่มคำด่ามา 3 ประโยค แล้วใส่ # นำหน้าเพื่อให้เป็นตัวหนาขนาดใหญ่
        chosen = random.sample(HEAVY_INSULTS, 3)
        return "\n".join([f"# {txt}" for txt in chosen])
    
    await deliver(interaction, payload, "heavy rage spam")

@bot.tree.command(name="invite", description="🔗 ยิงลิงก์ดิสของเรา")
async def cmd_invite(interaction: discord.Interaction):
    await deliver(interaction,
        f"🔥 **เข้าร่วมคอมมูนิตี้ของเรา** 🔥\n{DISCORD_LINK}\n⚡ POWERED BY GAMBALL ⚡",
        "invite spam")

# อัปเดต: ข้อความเขมรยาวขึ้น ด่าหนักขึ้น
@bot.tree.command(name="khmer", description="🇰🇭 ยิงข้อความเขมรด่าหนักๆ")
async def cmd_khmer(interaction: discord.Interaction):
    def payload():
        return random.choice(KHMER_TEXT)
    
    await deliver(interaction, payload, "heavy khmer spam")

# อัปเดต: ประกาศตัวหนา ยืดข้อความจากชุดคำด่าใหม่
@bot.tree.command(name="bold", description="📢 ยิงประกาศตัวหนาขนาดใหญ่")
async def cmd_bold(interaction: discord.Interaction):
    await deliver(interaction, lambda: f"# 🚨 {random.choice(HEAVY_INSULTS)} 🚨", "bold announce")

@bot.tree.command(name="glitch", description="☠️ ยิงข้อความกลิตช์ปีศาจ")
async def cmd_glitch(interaction: discord.Interaction):
    await deliver(interaction, " ".join(GLITCH_WORDS), "glitch")

@bot.tree.command(name="threat", description="👑 ยิงคำขู่ยึดเซิร์ฟเวอร์")
async def cmd_threat(interaction: discord.Interaction):
    await deliver(interaction,
        "🔥 เซิร์ฟเวอร์นี้ถูกยึดครองโดย GAMBALL เรียบร้อยแล้ว พวกมึงไม่มีทางรอด พังยับกันหมดแล้วไอ้พวกโง่ 🔥",
        "takeover threat")

@bot.tree.command(name="spoiler", description="🕶️ ยิงข้อความซ่อนสปอยล์")
async def cmd_spoiler(interaction: discord.Interaction):
    await deliver(interaction,
        lambda: "||" + " |||| ".join(random.sample(HEAVY_INSULTS, 2)) + "||",
        "spoiler flood")

@bot.tree.command(name="nuke", description="⚡ ทำลายล้างสูงสุด — รวมทุกอย่าง")
async def cmd_nuke(interaction: discord.Interaction):
    def payload():
        return random.choice([
            "".join(random.sample(EMOJIS, 30)),
            "\n".join([f"# {txt}" for txt in random.sample(HEAVY_INSULTS, 2)]),
            " ".join(random.sample(SPECIAL_SYMBOLS, 3)),
            " ".join(GLITCH_WORDS),
            random.choice(KHMER_TEXT),
            f"# 🚨 {random.choice(HEAVY_INSULTS)} 🚨",
            f"⚡ {random.choice(HEAVY_INSULTS)} — GAMBALL {DISCORD_LINK} ⚡",
        ])
    await deliver(interaction, payload, "nuke")

bot.run(TOKEN)
