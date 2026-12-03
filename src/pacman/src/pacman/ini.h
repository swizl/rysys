/*
 *  ini.h
 *
 *  Copyright (c) 2013-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef PM_INI_H
#define PM_INI_H

类型定义 整数 (ini_parser_fn)(常量 字符 *file, 整数 line, 常量 字符 *section,
		字符 *key, 字符 *value, 空 *data);

整数 parse_ini(常量 字符 *file, ini_parser_fn cb, 空 *data);

#endif /* PM_INI_H */
