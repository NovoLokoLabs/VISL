-- Standalone reader. property_services uses vise.gameui and VISE::_DOOR_GET_INFO.
local data = require("property_data")
local service = require("property_services")(data, {screenClear=function() return true end})
local watch = require("garage_shutters")
vise.on_tick(watch(data, service, function(change)
    vise.log("Tandem " .. change.side .. " " .. change.state)
    vise.events.emit("homestead.shutter", change)
end))
