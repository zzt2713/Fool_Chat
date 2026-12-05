-- 时间查询插件
-- 宿主注入的 app 表提供：app.now() 返回 "yyyy-MM-dd HH:mm:ss"，app.log(msg) 写日志

plugin = {
    name = "query_datetime",
    description = "查询当前日期与时间，用户询问「现在几点」「今天几号」时调用",
    parameters = {
        type = "object",
        properties = {
            format = {
                type = "string",
                enum = { "datetime", "date", "time" },
                description = "返回格式：datetime 完整时间，date 仅日期，time 仅时间"
            }
        }
    }
}

-- 蔡勒公式：由年月日推算星期。沙箱没有 os 库，日期分量只能自己算
local function weekdayOf(y, m, d)
    if m < 3 then
        m = m + 12
        y = y - 1
    end
    local k = y % 100
    local j = math.floor(y / 100)
    local h = (d + math.floor(13 * (m + 1) / 5) + k + math.floor(k / 4)
               + math.floor(j / 4) + 5 * j) % 7
    -- h: 0=周六 1=周日 2=周一 …
    local names = { "星期六", "星期日", "星期一", "星期二", "星期三", "星期四", "星期五" }
    return names[h + 1]
end

local function twoDigits(n)
    if n < 10 then
        return "0" .. n
    end
    return tostring(n)
end

-- argsJson 是宿主传入的 JSON 字符串，这里做最小解析
function invoke(argsJson)
    local fmt = "datetime"
    -- 从 JSON 里抠出 format 字段，避免引入完整 JSON 库
    local matched = string.match(argsJson or "", '"format"%s*:%s*"(%a+)"')
    if matched then
        fmt = matched
    end

    local now = app.now()          -- "2026-12-15 14:30:05"
    local datePart = string.sub(now, 1, 10)
    local timePart = string.sub(now, 12)

    local y, mo, d = string.match(datePart, "(%d+)-(%d+)-(%d+)")
    local h, mi, se = string.match(timePart, "(%d+):(%d+):(%d+)")
    y, mo, d = tonumber(y), tonumber(mo), tonumber(d)
    h, mi, se = tonumber(h), tonumber(mi), tonumber(se)

    local result
    if fmt == "date" then
        result = datePart
    elseif fmt == "time" then
        result = timePart
    else
        result = now
    end

    -- 界面回执：宿主聊天区按 kind=clock 渲染成时钟卡，不再显示文字气泡。
    -- 这段只拼 ui 成员（不含外层大括号），由返回体统一包起来
    local ui =
        '"ui":{"kind":"clock","data":{' ..
        '"title":"' .. (fmt == "date" and "日期" or "本地时间") .. '",' ..
        '"tool":"query_datetime",' ..
        '"time":"' .. twoDigits(h) .. ":" .. twoDigits(mi) .. '",' ..
        '"seconds":":' .. twoDigits(se) .. '",' ..
        '"date":"' .. y .. ' 年 ' .. mo .. ' 月 ' .. d .. ' 日 · ' .. weekdayOf(y, mo, d) .. '",' ..
        '"hour":' .. h .. ',"minute":' .. mi .. ',"second":' .. se ..
        '}}'

    app.log("datetime plugin invoked, format=" .. fmt)
    return '{"status":"ok","data":{"value":"' .. result .. '"},' .. ui .. '}'
end
