// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (C) 2026 Tombo Works */

#include <linux/build_bug.h>
#include <linux/capability.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/if.h>
#include <linux/init.h>
#include <linux/ktime.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/netdevice.h>
#include <linux/of.h>
#include <linux/of_mdio.h>
#include <linux/phy.h>
#include <linux/rtnetlink.h>
#include <linux/string.h>
#include <linux/uaccess.h>

#include "f3rp70_phy_dump_mmd.h"
#include "f3rp70_phy_dump_uapi.h"

static_assert(sizeof(struct f3rp70_phy_dump_mmd_entry) == 8);
static_assert(sizeof(struct f3rp70_phy_dump_mmd_read) == 216);
static_assert(sizeof(struct f3rp70_phy_dump_converter_read) == 48);

struct f3rp70_phy_dump_mdio_ctx {
	struct mii_bus *bus;
	int phy_addr;
};

static int f3rp70_phy_dump_driver_mdio_write(void *context, u32 reg, u16 value)
{
	struct f3rp70_phy_dump_mdio_ctx *mdio = context;

	return __mdiobus_write(mdio->bus, mdio->phy_addr, reg, value);
}

static int f3rp70_phy_dump_driver_mdio_read(void *context, u32 reg)
{
	struct f3rp70_phy_dump_mdio_ctx *mdio = context;

	return __mdiobus_read(mdio->bus, mdio->phy_addr, reg);
}

static const struct f3rp70_phy_dump_mmd_ops f3rp70_phy_dump_driver_mdio_ops = {
	.write = f3rp70_phy_dump_driver_mdio_write,
	.read = f3rp70_phy_dump_driver_mdio_read,
};

static int f3rp70_phy_dump_driver_open(struct inode *inode, struct file *file)
{
	if (file->f_mode & FMODE_WRITE)
		return -EACCES;

	if (!capable(CAP_NET_ADMIN))
		return -EPERM;

	return nonseekable_open(inode, file);
}

/*
 * Caller holds RTNL and owns the returned net_device reference (must call
 * dev_put() on success). Uses &init_net because F3RP70 diagnostics always
 * target the root network namespace.
 */
static int f3rp70_phy_dump_driver_get_phy(u32 ifindex,
					  struct net_device **netdev_out,
					  struct phy_device **phydev_out)
{
	struct net_device *netdev;
	struct phy_device *phydev;
	int result;

	netdev = dev_get_by_index(&init_net, ifindex);
	if (!netdev)
		return -ENODEV;
	if (!(netdev->flags & IFF_UP) || !netif_running(netdev)) {
		result = -ENETDOWN;
		goto put_netdev;
	}
	phydev = netdev->phydev;
	if (!phydev || phydev->attached_dev != netdev || !phydev->mdio.bus ||
	    !phydev->drv ||
	    !f3rp70_phy_dump_mmd_supported_phy(phydev->mdio.addr, phydev->phy_id)) {
		result = -ENODEV;
		goto put_netdev;
	}
	*netdev_out = netdev;
	*phydev_out = phydev;
	return 0;

put_netdev:
	dev_put(netdev);
	return result;
}

static int
f3rp70_phy_dump_driver_validate_mmd_req(const struct f3rp70_phy_dump_mmd_read *request)
{
	if (!request->ifindex || request->reserved ||
	    request->start_boottime_ns || request->end_boottime_ns ||
	    memchr_inv(request->ifname, 0, sizeof(request->ifname)) ||
	    memchr_inv(request->bus_id, 0, sizeof(request->bus_id)) ||
	    memchr_inv(request->driver, 0, sizeof(request->driver)) ||
	    memchr_inv(request->values, 0, sizeof(request->values)))
		return -EINVAL;
	return 0;
}

/*
 * Lock order: rtnl_lock() -> phydev->lock -> phy_lock_mdio_bus().
 * Holding the MDIO bus lock across the 4-step C22 indirect MMD transaction
 * prevents phylib polling from interleaving MII_MMD_CTRL/DATA accesses.
 */
static int f3rp70_phy_dump_driver_mmd_read(unsigned long argument)
{
	struct f3rp70_phy_dump_mmd_read request;
	struct f3rp70_phy_dump_mmd_value values[F3RP70_PHY_DUMP_MMD_VALUE_COUNT];
	struct f3rp70_phy_dump_mdio_ctx mdio;
	enum f3rp70_phy_dump_mmd_stage failed_stage = F3RP70_PHY_DUMP_MMD_STAGE_DEVAD;
	struct net_device *netdev = NULL;
	struct phy_device *phydev;
	size_t failed_index = 0;
	size_t index;
	bool mmd_failed = false;
	int result;

	if (copy_from_user(&request, (void __user *)argument, sizeof(request)))
		return -EFAULT;

	result = f3rp70_phy_dump_driver_validate_mmd_req(&request);
	if (result)
		return result;

	rtnl_lock();
	result = f3rp70_phy_dump_driver_get_phy(request.ifindex, &netdev,
						&phydev);
	if (result)
		goto unlock_rtnl;

	if ((request.phy_addr && phydev->mdio.addr != request.phy_addr) ||
	    (request.phy_id && phydev->phy_id != request.phy_id)) {
		result = -ENODEV;
		goto unlock_rtnl;
	}

	if (strscpy(request.ifname, netdev->name, sizeof(request.ifname)) < 0 ||
	    strscpy(request.bus_id, phydev->mdio.bus->id, sizeof(request.bus_id)) < 0 ||
	    strscpy(request.driver, phydev->drv->name, sizeof(request.driver)) < 0) {
		result = -EOVERFLOW;
		goto unlock_rtnl;
	}
	request.phy_addr = phydev->mdio.addr;
	request.phy_id = phydev->phy_id;

	mutex_lock(&phydev->lock);
	phy_lock_mdio_bus(phydev);
	mdio.bus = phydev->mdio.bus;
	mdio.phy_addr = request.phy_addr;
	request.start_boottime_ns = ktime_get_boottime_ns();
	result = f3rp70_phy_dump_mmd_read_snapshot(request.phy_addr,
						   request.phy_id,
						   &f3rp70_phy_dump_driver_mdio_ops,
						   &mdio, values,
						   &failed_index, &failed_stage);
	request.end_boottime_ns = ktime_get_boottime_ns();
	phy_unlock_mdio_bus(phydev);
	mutex_unlock(&phydev->lock);

	if (result < 0) {
		if (failed_index < F3RP70_PHY_DUMP_MMD_VALUE_COUNT) {
			const struct f3rp70_phy_dump_mmd_value *failed =
				&f3rp70_phy_dump_mmd_allowlist[failed_index];

			pr_err_ratelimited("f3rp70-phy-dump: if=%s ifindex=%u phy=%u devad=0x%02x reg=0x%02x stage=%s error=%d\n",
					   request.ifname, request.ifindex,
					   request.phy_addr, failed->devad,
					   failed->reg,
					   f3rp70_phy_dump_mmd_stage_name(failed_stage),
					   result);
			mmd_failed = true;
		}
		goto unlock_rtnl;
	}

	for (index = 0; index < F3RP70_PHY_DUMP_MMD_VALUE_COUNT; index++) {
		request.values[index].devad = values[index].devad;
		request.values[index].reg = values[index].reg;
		request.values[index].value = values[index].value;
	}
	result = 0;

unlock_rtnl:
	if (netdev)
		dev_put(netdev);
	rtnl_unlock();

	if (result < 0) {
		if (!mmd_failed) {
			if (result == -ENETDOWN)
				pr_warn_ratelimited("f3rp70-phy-dump: mmd ifindex=%u rejected error=%d\n",
						    request.ifindex, result);
			else
				pr_err_ratelimited("f3rp70-phy-dump: mmd ifindex=%u rejected error=%d\n",
						   request.ifindex, result);
		}
		return result;
	}

	if (copy_to_user((void __user *)argument, &request, sizeof(request)))
		return -EFAULT;

	return 0;
}

static int
f3rp70_phy_dump_driver_resolve_conv_node(struct device_node *converter_np,
					 unsigned int converter_addr,
					 struct mii_bus **bus_out,
					 const char **stage)
{
	struct device_node *mdio_np;
	struct mii_bus *bus;
	struct mdio_device *mdiodev;
	u32 reg;

	*stage = "converter-reg";
	if (of_property_read_u32(converter_np, "reg", &reg) ||
	    reg != converter_addr)
		return -EINVAL;

	*stage = "mdio-parent";
	mdio_np = of_get_parent(converter_np);
	if (!mdio_np)
		return -ENODEV;

	*stage = "mdio-bus";
	bus = of_mdio_find_bus(mdio_np);
	of_node_put(mdio_np);
	if (!bus)
		return -ENODEV;

	*stage = "mdio-device";
	mdiodev = of_mdio_find_device(converter_np);
	if (!mdiodev) {
		put_device(&bus->dev);
		return -ENODEV;
	}

	*stage = "mdio-identity";
	if (mdiodev->bus != bus || mdiodev->addr != converter_addr) {
		put_device(&mdiodev->dev);
		put_device(&bus->dev);
		return -EINVAL;
	}
	put_device(&mdiodev->dev);
	*bus_out = bus;
	return 0;
}

/*
 * Resolves the unique xlnx,gmii-to-rgmii-1.0 converter MDIO bus referencing
 * phydev. Caller owns the returned mii_bus device reference on success.
 */
static int f3rp70_phy_dump_driver_find_converter_bus(struct phy_device *phydev,
						     unsigned int converter_addr,
						     struct mii_bus **bus_out,
						     const char **stage)
{
	struct device_node *converter_np;
	struct device_node *phy_np = phydev->mdio.dev.of_node;
	struct device_node *converter_phy_np;
	struct mii_bus *found_bus = NULL;
	struct mii_bus *bus;
	int result = -ENODEV;

	*stage = "phy-node";
	if (!phy_np)
		return -ENODEV;

	*stage = "converter-node";
	for_each_compatible_node(converter_np, NULL, "xlnx,gmii-to-rgmii-1.0") {
		if (!of_device_is_available(converter_np))
			continue;

		converter_phy_np = of_parse_phandle(converter_np, "phy-handle", 0);
		if (!converter_phy_np)
			continue;

		if (converter_phy_np != phy_np) {
			of_node_put(converter_phy_np);
			continue;
		}
		of_node_put(converter_phy_np);

		result = f3rp70_phy_dump_driver_resolve_conv_node(converter_np,
								  converter_addr,
								  &bus, stage);
		if (result) {
			of_node_put(converter_np);
			goto out;
		}

		if (found_bus) {
			*stage = "duplicate-converter";
			put_device(&bus->dev);
			put_device(&found_bus->dev);
			found_bus = NULL;
			result = -EEXIST;
			of_node_put(converter_np);
			goto out;
		}

		found_bus = bus;
		result = 0;
	}

out:
	if (result) {
		if (found_bus)
			put_device(&found_bus->dev);
		return result;
	}

	*bus_out = found_bus;
	return 0;
}

static int f3rp70_phy_dump_driver_converter_read(unsigned long argument)
{
	struct f3rp70_phy_dump_converter_read request;
	struct net_device *netdev = NULL;
	struct phy_device *phydev;
	struct mii_bus *bus = NULL;
	const char *stage = "netdev-phy";
	int converter_addr = -1;
	int result;

	if (copy_from_user(&request, (void __user *)argument, sizeof(request)))
		return -EFAULT;

	if (!request.ifindex || request.converter_addr || request.value ||
	    request.reserved)
		return -EINVAL;
	if (memchr_inv(request.bus_id, 0, sizeof(request.bus_id)))
		return -EINVAL;

	rtnl_lock();
	result = f3rp70_phy_dump_driver_get_phy(request.ifindex, &netdev,
						&phydev);
	if (result)
		goto unlock_rtnl;

	/* Mirror MMD_READ: phy_addr == 0 accepts the attached supported PHY. */
	if (request.phy_addr && phydev->mdio.addr != request.phy_addr) {
		result = -ENODEV;
		goto unlock_rtnl;
	}
	request.phy_addr = phydev->mdio.addr;

	converter_addr = f3rp70_phy_dump_mmd_converter_addr(phydev->mdio.addr);
	if (converter_addr < 0) {
		result = converter_addr;
		goto unlock_rtnl;
	}

	result = f3rp70_phy_dump_driver_find_converter_bus(phydev,
							   converter_addr,
							   &bus, &stage);
	if (result)
		goto unlock_rtnl;

	stage = "bus-id";
	if (strscpy(request.bus_id, bus->id, sizeof(request.bus_id)) < 0) {
		result = -EOVERFLOW;
		goto put_bus;
	}

	stage = "read";
	result = mdiobus_read(bus, converter_addr, F3RP70_PHY_DUMP_CONVERTER_REG);
	if (result < 0)
		goto put_bus;

	request.converter_addr = converter_addr;
	request.value = result;
	result = 0;

put_bus:
	if (result)
		pr_err_ratelimited("f3rp70-phy-dump: converter if=%s ifindex=%u phy=%u addr=%d bus=%s reg=0x%02x stage=%s error=%d\n",
				   netdev->name, request.ifindex,
				   request.phy_addr, converter_addr, bus->id,
				   F3RP70_PHY_DUMP_CONVERTER_REG, stage,
				   result);
	put_device(&bus->dev);
unlock_rtnl:
	if (result && !bus) {
		if (result == -ENETDOWN)
			pr_warn_ratelimited("f3rp70-phy-dump: converter if=%s ifindex=%u phy=%u addr=%d reg=0x%02x stage=%s error=%d\n",
					    netdev ? netdev->name : "unknown",
					    request.ifindex, request.phy_addr,
					    converter_addr,
					    F3RP70_PHY_DUMP_CONVERTER_REG,
					    stage, result);
		else
			pr_err_ratelimited("f3rp70-phy-dump: converter if=%s ifindex=%u phy=%u addr=%d reg=0x%02x stage=%s error=%d\n",
					   netdev ? netdev->name : "unknown",
					   request.ifindex, request.phy_addr,
					   converter_addr,
					   F3RP70_PHY_DUMP_CONVERTER_REG,
					   stage, result);
	}
	if (netdev)
		dev_put(netdev);
	rtnl_unlock();
	if (result)
		return result;

	if (copy_to_user((void __user *)argument, &request, sizeof(request)))
		return -EFAULT;

	return 0;
}

static long f3rp70_phy_dump_driver_ioctl(struct file *file,
					 unsigned int command,
					 unsigned long argument)
{
	(void)file;

	switch (command) {
	case F3RP70_PHY_DUMP_IOC_MMD_READ:
		if (!capable(CAP_NET_ADMIN))
			return -EPERM;
		return f3rp70_phy_dump_driver_mmd_read(argument);
	case F3RP70_PHY_DUMP_IOC_CONVERTER_READ:
		if (!capable(CAP_NET_ADMIN))
			return -EPERM;
		return f3rp70_phy_dump_driver_converter_read(argument);
	default:
		return -ENOTTY;
	}
}

static const struct file_operations f3rp70_phy_dump_driver_fops = {
	.owner = THIS_MODULE,
	.open = f3rp70_phy_dump_driver_open,
	.unlocked_ioctl = f3rp70_phy_dump_driver_ioctl,
};

static struct miscdevice f3rp70_phy_dump_driver_device = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "f3rp70-phy-dump",
	.fops = &f3rp70_phy_dump_driver_fops,
	.mode = 0400,
};

static int __init f3rp70_phy_dump_driver_init(void)
{
	return misc_register(&f3rp70_phy_dump_driver_device);
}

static void __exit f3rp70_phy_dump_driver_exit(void)
{
	misc_deregister(&f3rp70_phy_dump_driver_device);
}

module_init(f3rp70_phy_dump_driver_init);
module_exit(f3rp70_phy_dump_driver_exit);

MODULE_DESCRIPTION("Read-only F3RP70 KSZ9031 PHY MMD and converter ioctl device");
MODULE_AUTHOR("Tombo Works");
MODULE_LICENSE("GPL");
